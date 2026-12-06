package com.aroma.next;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.PixelFormat;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Binder;
import android.os.Build;
import android.os.IBinder;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Display;
import android.view.Surface;
import android.view.SurfaceControl;

import java.io.BufferedInputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.lang.reflect.Method;
import java.nio.MappedByteBuffer;
import java.nio.channels.FileChannel;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Minimal root app_process bridge enabling AROMA-Next-Installer's native Touch GUI
 * and speaker AudioTrack playback directly inside booted Android (BOOTMODE=1:
 * Magisk / KernelSU / APatch) on Android 10+ (API 29-37+).
 *
 * Protocol over stdin/stdout pipes:
 *   Startup stdout: "READY <width> <height> <refresh_hz>\n"
 *                   or "ERR <reason>\n"
 *   stdin commands:
 *     'F' (0x46) -> blit shared mmap RGBA_8888 framebuffer to SurfaceControl, reply 'K'
 *     'A' (0x41) -> uint32_le rate, uint32_le channels, uint32_le byteLen, byte[byteLen] PCM S16LE
 *                   plays asynchronously via Android AudioTrack (speakers / active audio route)
 *     'W' (0x57) -> poke IPowerManager.userActivity so screen stays awake during interaction
 *     'B' (0x42) -> uint8 pct (5..100): set IDisplayManager temporary brightness override
 *     'Q' (0x51) or EOF -> tear down SurfaceControl and exit cleanly
 */
public final class AniBridge {
    private static final int MAX_AUDIO_BYTES = 4 * 1024 * 1024;
    private static final int MAX_CONCURRENT_SOUNDS = 4;
    private static final boolean DEBUG = "1".equals(System.getenv("AROMA_ANDROID_DEBUG"));

    private static Object sPowerManager;
    private static Method sUserActivity4;
    private static Method sUserActivity3;
    private static Object sDisplayManager;
    private static Method sSetTempBright2;
    private static Method sSetTempBright1;
    private static volatile float sOverrideBrightness = Float.NaN;
    private static IBinder sWakeLockToken;
    private static volatile boolean sWakeLockHeld = false;
    private static volatile boolean sRunning = true;
    private static long sLastWakeMs = 0L;

    /* PowerManager.SCREEN_BRIGHT_WAKE_LOCK (0x0a) | PowerManager.ON_AFTER_RELEASE (0x20000000) */
    private static final int WAKE_LOCK_FLAGS = 0x2000000a;

    private static final AtomicInteger sActiveSounds = new AtomicInteger(0);
    private static final ExecutorService sAudioPool = Executors.newCachedThreadPool(r -> {
        Thread t = new Thread(r, "ani-audio");
        t.setDaemon(true);
        return t;
    });

    private static void initPowerManager() {
        try {
            Class<?> smCls = Class.forName("android.os.ServiceManager");
            IBinder binder = (IBinder) smCls.getMethod("getService", String.class).invoke(null, "power");
            if (binder == null) return;
            Class<?> stubCls = Class.forName("android.os.IPowerManager$Stub");
            sPowerManager = stubCls.getMethod("asInterface", IBinder.class).invoke(null, binder);
            if (sPowerManager == null) return;
            try {
                sUserActivity4 = sPowerManager.getClass().getMethod(
                        "userActivity", int.class, long.class, int.class, int.class);
            } catch (Throwable ignored) {}
            try {
                sUserActivity3 = sPowerManager.getClass().getMethod(
                        "userActivity", long.class, int.class, int.class);
            } catch (Throwable ignored) {}
        } catch (Throwable ignored) {}
    }

    private static void initDisplayManager() {
        try {
            Class<?> smCls = Class.forName("android.os.ServiceManager");
            IBinder binder = (IBinder) smCls.getMethod("getService", String.class).invoke(null, "display");
            if (binder == null) return;
            Class<?> stubCls = Class.forName("android.hardware.display.IDisplayManager$Stub");
            sDisplayManager = stubCls.getMethod("asInterface", IBinder.class).invoke(null, binder);
            if (sDisplayManager == null) return;
            try {
                sSetTempBright2 = sDisplayManager.getClass().getMethod(
                        "setTemporaryBrightness", int.class, float.class);
            } catch (Throwable ignored) {}
            try {
                sSetTempBright1 = sDisplayManager.getClass().getMethod(
                        "setTemporaryBrightness", float.class);
            } catch (Throwable ignored) {}
        } catch (Throwable ignored) {}
    }

    private static synchronized void applyTemporaryBrightness(float brightness) {
        if (sDisplayManager == null) return;
        try {
            if (sSetTempBright2 != null) {
                sSetTempBright2.invoke(sDisplayManager, Display.DEFAULT_DISPLAY, brightness);
                if (DEBUG) System.err.println("AniBridge setTemporaryBrightness(id, " + brightness + ")");
                return;
            }
            if (sSetTempBright1 != null) {
                sSetTempBright1.invoke(sDisplayManager, brightness);
                if (DEBUG) System.err.println("AniBridge setTemporaryBrightness(" + brightness + ")");
            }
        } catch (Throwable t) {
            if (DEBUG) System.err.println("AniBridge setTemporaryBrightness failed: " + t);
        }
    }

    private static void acquireKeepScreenOnWakeLock() {
        if (sPowerManager == null || sWakeLockHeld) return;
        sWakeLockToken = new Binder();
        for (Method m : sPowerManager.getClass().getMethods()) {
            if (!"acquireWakeLock".equals(m.getName())) continue;
            Class<?>[] pt = m.getParameterTypes();
            if (pt.length < 4) continue;
            if (!IBinder.class.isAssignableFrom(pt[0]) || pt[1] != int.class
                    || pt[2] != String.class || pt[3] != String.class) {
                continue;
            }
            Object[] invokeArgs = new Object[pt.length];
            invokeArgs[0] = sWakeLockToken;
            invokeArgs[1] = WAKE_LOCK_FLAGS;
            invokeArgs[2] = "AROMA-Next-Installer";
            invokeArgs[3] = "android";
            for (int i = 4; i < pt.length; i++) {
                if (pt[i] == int.class) {
                    invokeArgs[i] = Display.DEFAULT_DISPLAY;
                } else if (pt[i] == boolean.class) {
                    invokeArgs[i] = Boolean.FALSE;
                } else {
                    invokeArgs[i] = null;
                }
            }
            try {
                m.invoke(sPowerManager, invokeArgs);
                sWakeLockHeld = true;
                if (DEBUG) System.err.println("AniBridge wakeLock acquired via " + pt.length + "-arg overload");
                return;
            } catch (Throwable t) {
                if (DEBUG) System.err.println("AniBridge wakeLock(" + pt.length + ") failed: " + t);
            }
        }
    }

    private static void releaseKeepScreenOnWakeLock() {
        if (sPowerManager == null || !sWakeLockHeld || sWakeLockToken == null) return;
        sWakeLockHeld = false;
        try {
            Method rel = sPowerManager.getClass().getMethod("releaseWakeLock", IBinder.class, int.class);
            rel.invoke(sPowerManager, sWakeLockToken, 0);
            if (DEBUG) System.err.println("AniBridge wakeLock released");
        } catch (Throwable ignored) {}
    }

    private static boolean isScreenInteractive() {
        if (sPowerManager == null) return true;
        try {
            Object res = sPowerManager.getClass().getMethod("isInteractive").invoke(sPowerManager);
            if (res instanceof Boolean) {
                return (Boolean) res;
            }
        } catch (Throwable ignored) {}
        return true;
    }

    private static synchronized void pokeUserActivity() {
        if (sPowerManager == null) return;
        if (!isScreenInteractive()) return;
        long now = SystemClock.uptimeMillis();
        if (now - sLastWakeMs < 2500L) return;
        sLastWakeMs = now;
        try {
            if (sUserActivity4 != null) {
                sUserActivity4.invoke(sPowerManager, Display.DEFAULT_DISPLAY, now, 0, 0);
            } else if (sUserActivity3 != null) {
                sUserActivity3.invoke(sPowerManager, now, 0, 0);
            }
        } catch (Throwable t) {
            if (DEBUG) System.err.println("AniBridge userActivity failed: " + t);
        }
    }

    private static int[] queryDisplayMetrics() {
        int w = 0, h = 0, fps = 60;
        try {
            Class<?> dmgCls = Class.forName("android.hardware.display.DisplayManagerGlobal");
            Object dmg = dmgCls.getMethod("getInstance").invoke(null);
            Object di = dmgCls.getMethod("getDisplayInfo", int.class).invoke(dmg, Display.DEFAULT_DISPLAY);
            if (di != null) {
                try {
                    Object mode = di.getClass().getMethod("getMode").invoke(di);
                    if (mode instanceof Display.Mode) {
                        Display.Mode m = (Display.Mode) mode;
                        w = m.getPhysicalWidth();
                        h = m.getPhysicalHeight();
                        int r = Math.round(m.getRefreshRate());
                        if (r >= 30 && r <= 240) fps = r;
                    }
                } catch (Throwable ignored) {}
                if (w <= 0 || h <= 0) {
                    w = di.getClass().getField("logicalWidth").getInt(di);
                    h = di.getClass().getField("logicalHeight").getInt(di);
                }
            }
        } catch (Throwable ignored) {}
        if (w < 240 || h < 240 || w > 4096 || h > 4096) {
            return null;
        }
        return new int[]{w, h, fps};
    }

    private static void readFully(InputStream in, byte[] buf, int len) throws IOException {
        int off = 0;
        while (off < len) {
            int n = in.read(buf, off, len - off);
            if (n < 0) throw new EOFException();
            off += n;
        }
    }

    private static int readLeInt(byte[] b, int off) {
        return (b[off] & 0xff)
                | ((b[off + 1] & 0xff) << 8)
                | ((b[off + 2] & 0xff) << 16)
                | ((b[off + 3] & 0xff) << 24);
    }

    private static void playPcmAsync(final byte[] pcm, final int rate, final int channels) {
        if (pcm == null || pcm.length < 4) return;
        if (rate < 8000 || rate > 96000 || (channels != 1 && channels != 2)) return;
        if (sActiveSounds.get() >= MAX_CONCURRENT_SOUNDS) return;

        sActiveSounds.incrementAndGet();
        sAudioPool.execute(() -> {
            AudioTrack track = null;
            try {
                int chMask = (channels == 1)
                        ? AudioFormat.CHANNEL_OUT_MONO
                        : AudioFormat.CHANNEL_OUT_STEREO;
                int frameBytes = channels * 2;
                int minBuf = AudioTrack.getMinBufferSize(rate, chMask, AudioFormat.ENCODING_PCM_16BIT);
                if (minBuf < 2048) minBuf = 2048;
                int bufBytes = Math.max(pcm.length, minBuf);
                bufBytes = ((bufBytes + frameBytes - 1) / frameBytes) * frameBytes;
                byte[] data = pcm;
                if (data.length < bufBytes) {
                    data = new byte[bufBytes];
                    System.arraycopy(pcm, 0, data, 0, pcm.length);
                }

                track = new AudioTrack.Builder()
                        .setAudioAttributes(new AudioAttributes.Builder()
                                .setUsage(AudioAttributes.USAGE_MEDIA)
                                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                                .build())
                        .setAudioFormat(new AudioFormat.Builder()
                                .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                                .setSampleRate(rate)
                                .setChannelMask(chMask)
                                .build())
                        .setBufferSizeInBytes(bufBytes)
                        .setTransferMode(AudioTrack.MODE_STATIC)
                        .build();
                if (track.getState() == AudioTrack.STATE_UNINITIALIZED) {
                    if (DEBUG) System.err.println("AniBridge audio init failed state=" + track.getState());
                    return;
                }
                track.setVolume(AudioTrack.getMaxVolume());
                int written = track.write(data, 0, data.length);
                if (DEBUG) {
                    System.err.println("AniBridge audio play rate=" + rate + " ch=" + channels
                            + " pcm=" + pcm.length + " buf=" + bufBytes + " written=" + written
                            + " state=" + track.getState());
                }
                if (written <= 0 || track.getState() != AudioTrack.STATE_INITIALIZED) {
                    return;
                }
                track.play();
                long durMs = ((long) (pcm.length / frameBytes) * 1000L) / rate;
                long waitMs = Math.min(Math.max(durMs + 140L, 180L), 5000L);
                Thread.sleep(waitMs);
            } catch (Throwable t) {
                if (DEBUG) System.err.println("AniBridge audio error: " + t);
            } finally {
                if (track != null) {
                    try { track.stop(); } catch (Throwable ignored) {}
                    try { track.release(); } catch (Throwable ignored) {}
                }
                sActiveSounds.decrementAndGet();
            }
        });
    }

    private static Canvas lockBestCanvas(Surface surface, boolean[] useHardware) {
        if (useHardware[0]) {
            try {
                Canvas c = surface.lockHardwareCanvas();
                if (c != null) return c;
            } catch (Throwable t) {
                useHardware[0] = false;
                if (DEBUG) System.err.println("AniBridge lockHardwareCanvas fallback: " + t);
            }
        }
        return surface.lockCanvas(null);
    }

    public static void main(String[] args) {
        if (Build.VERSION.SDK_INT < 29) {
            System.out.println("ERR UNSUPPORTED_SDK");
            System.out.flush();
            System.exit(2);
            return;
        }
        if (args == null || args.length < 1 || args[0] == null || args[0].isEmpty()) {
            System.out.println("ERR MISSING_FB_PATH");
            System.out.flush();
            System.exit(2);
            return;
        }

        SurfaceControl sc = null;
        Surface surface = null;
        Bitmap bmp = null;
        RandomAccessFile raf = null;

        try {
            Looper.prepareMainLooper();
            initPowerManager();
            initDisplayManager();
            if (!isScreenInteractive()) {
                System.out.println("ERR SCREEN_OFF");
                System.out.flush();
                System.exit(3);
                return;
            }

            int[] dm = queryDisplayMetrics();
            if (dm == null) {
                System.out.println("ERR NO_DISPLAY");
                System.out.flush();
                System.exit(4);
                return;
            }
            int w = dm[0];
            int h = dm[1];
            int fps = dm[2];
            long fbBytes = (long) w * (long) h * 4L;

            raf = new RandomAccessFile(args[0], "rw");
            raf.setLength(fbBytes);
            MappedByteBuffer mbb = raf.getChannel().map(FileChannel.MapMode.READ_ONLY, 0L, fbBytes);

            sc = new SurfaceControl.Builder()
                    .setName("AROMA-Next-Installer")
                    .setBufferSize(w, h)
                    .setFormat(PixelFormat.RGBA_8888)
                    .setOpaque(true)
                    .build();

            new SurfaceControl.Transaction()
                    .setLayer(sc, 0x7fffffff)
                    .setPosition(sc, 0f, 0f)
                    .setAlpha(sc, 1.0f)
                    .setVisibility(sc, true)
                    .apply();

            surface = new Surface(sc);
            bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            final boolean[] useHardwareCanvas = new boolean[]{true};

            // Present initial solid black frame via GPU HardwareCanvas (AFBC + proper acquireFence)
            Canvas initCanvas = lockBestCanvas(surface, useHardwareCanvas);
            if (initCanvas != null) {
                initCanvas.drawColor(0xFF000000);
                surface.unlockCanvasAndPost(initCanvas);
            }
            if (DEBUG) System.err.println("AniBridge canvas mode=" + (useHardwareCanvas[0] ? "HARDWARE" : "SOFTWARE"));
            acquireKeepScreenOnWakeLock();
            if (!sWakeLockHeld) {
                pokeUserActivity();
            }

            // Daemon heartbeat: keeps Android screen awake past 15s/30s auto-timeout and
            // gracefully hides/restores SurfaceControl if external screen-off ever occurs
            final SurfaceControl scRef = sc;
            final boolean[] overlayVisible = new boolean[]{true};
            Thread wakeThread = new Thread(() -> {
                while (sRunning) {
                    try {
                        Thread.sleep(6000L);
                    } catch (InterruptedException ignored) {
                        break;
                    }
                    if (!sRunning) break;
                    boolean interactive = isScreenInteractive();
                    if (interactive) {
                        if (!sWakeLockHeld) {
                            pokeUserActivity();
                        }
                        float ov = sOverrideBrightness;
                        if (!Float.isNaN(ov)) {
                            applyTemporaryBrightness(ov);
                        }
                        if (!overlayVisible[0]) {
                            try {
                                new SurfaceControl.Transaction().setVisibility(scRef, true).apply();
                                overlayVisible[0] = true;
                            } catch (Throwable ignored) {}
                        }
                    } else if (overlayVisible[0]) {
                        try {
                            new SurfaceControl.Transaction().setVisibility(scRef, false).apply();
                            overlayVisible[0] = false;
                        } catch (Throwable ignored) {}
                    }
                }
            }, "ani-keepawake");
            wakeThread.setDaemon(true);
            wakeThread.start();

            int tzOffMin = java.util.TimeZone.getDefault().getOffset(System.currentTimeMillis()) / 60000;
            OutputStream out = System.out;
            out.write(("READY " + w + " " + h + " " + fps + " " + tzOffMin + "\n").getBytes("US-ASCII"));
            out.flush();

            BufferedInputStream in = new BufferedInputStream(System.in, 65536);
            byte[] hdr = new byte[12];
            while (true) {
                int cmd = in.read();
                if (cmd < 0 || cmd == 'Q') {
                    break;
                }
                if (cmd == 'F') {
                    if (isScreenInteractive()) {
                        if (!overlayVisible[0]) {
                            try {
                                new SurfaceControl.Transaction().setVisibility(scRef, true).apply();
                                overlayVisible[0] = true;
                            } catch (Throwable ignored) {}
                        }
                        mbb.position(0);
                        bmp.copyPixelsFromBuffer(mbb);
                        Canvas c = lockBestCanvas(surface, useHardwareCanvas);
                        if (c != null) {
                            c.drawBitmap(bmp, 0f, 0f, null);
                            surface.unlockCanvasAndPost(c);
                        }
                    } else if (overlayVisible[0]) {
                        try {
                            new SurfaceControl.Transaction().setVisibility(scRef, false).apply();
                            overlayVisible[0] = false;
                        } catch (Throwable ignored) {}
                    }
                    out.write('K');
                    out.flush();
                } else if (cmd == 'A') {
                    readFully(in, hdr, 12);
                    int rate = readLeInt(hdr, 0);
                    int ch = readLeInt(hdr, 4);
                    int byteLen = readLeInt(hdr, 8);
                    if (byteLen <= 0 || byteLen > MAX_AUDIO_BYTES) {
                        break;
                    }
                    byte[] pcm = new byte[byteLen];
                    readFully(in, pcm, byteLen);
                    playPcmAsync(pcm, rate, ch);
                } else if (cmd == 'W') {
                    if (!sWakeLockHeld) {
                        pokeUserActivity();
                    }
                } else if (cmd == 'B') {
                    int pct = in.read();
                    if (pct < 0) break;
                    if (pct < 5) pct = 5;
                    if (pct > 100) pct = 100;
                    float b = pct / 100.0f;
                    sOverrideBrightness = b;
                    applyTemporaryBrightness(b);
                }
            }
        } catch (Throwable t) {
            try {
                System.err.println("AniBridge error: " + t.getClass().getSimpleName() + ": " + t.getMessage());
            } catch (Throwable ignored) {}
        } finally {
            sRunning = false;
            if (!Float.isNaN(sOverrideBrightness)) {
                sOverrideBrightness = Float.NaN;
                applyTemporaryBrightness(Float.NaN);
            }
            releaseKeepScreenOnWakeLock();
            try { sAudioPool.shutdownNow(); } catch (Throwable ignored) {}
            if (surface != null) {
                try { surface.release(); } catch (Throwable ignored) {}
            }
            if (bmp != null) {
                try { bmp.recycle(); } catch (Throwable ignored) {}
            }
            if (sc != null) {
                try {
                    new SurfaceControl.Transaction()
                            .setVisibility(sc, false)
                            .reparent(sc, null)
                            .apply();
                } catch (Throwable ignored) {}
                try { sc.release(); } catch (Throwable ignored) {}
            }
            if (raf != null) {
                try { raf.close(); } catch (Throwable ignored) {}
            }
            System.exit(0);
        }
    }
}
