# Changelog

All notable changes in **AROMA-Next-Installer** are documented per release below, starting from the fork off `amarullz/AROMA-Installer` (commit `de82ccc`).

---

## [V26.12-RC5] — 2026-12-06

### 🚀 Architectural Leap: 32-Bit TrueColor ARGB8888 + Dirty-Rects + 128-Bit ARM NEON SIMD
- **Native 32-Bit ARGB8888 Rendering Pipeline (`src/aroma.h`, `src/libs/aroma_graph.c`, `src/libs/aroma_png.c`, all UI controls):**
  - Replaced legacy 2011 16-bit RGB565 `CANVAS` internals (`word`) with native 32-bit `uint32_t` ARGB8888 (`0xAARRGGBB`) and 64-bit `colorpair` highlight structs (`AG_PACK_COLORPAIR`).
  - Eliminated 16-bit color banding and software Bayer/error-diffusion dithering across Material 3 gradients, dark AMOLED surfaces, and FreeType LCD-antialiased typography.
  - Upgraded `Vol-Down + Power` screenshots (`apng_save_rgb565`) to lossless true 24-bit RGB PNG export directly from the 32-bit canvas (while preserving legacy 16-bit `fbdev` compatibility on older panels).
- **128-Bit ARM NEON SIMD Kernels (`src/libs/neon/blt_neon.c`) for BOTH `arm64-v8a` & `armeabi-v7a`:**
  - Rewrote SIMD blitting from scratch using pure C NEON intrinsics (`<arm_neon.h>`): `ag_neon_fill32`, `ag_neon_swizzle32_row` (16 px/iter `vld4q_u8`/`vst4q_u8` + fast opaque-OR path when native BGRA matches), `ag_neon_blend_const_row`, `ag_neon_blend_buf_row`, and `ag_neon_argb32_to_rgb565`.
  - Accelerated solid fills, translucent overlays, rounded-gradient interior spans, and 60–120Hz screen fade transitions (`ag_sync_fade_thread`).
- **Double-Buffer Coherent Dirty-Rect Blitting (`src/libs/aroma_graph.c`, `src/libs/aroma_freetype.c`):**
  - Tracks per-canvas dirty bounding boxes (`ag_mark_dirty`, `ag_mark_dirty_all`, `ag_clear_dirty`) and unions the previous frame's dirty region with the current frame in `ag_sync()` so double-buffered DRM/Android backbuffers stay 100% coherent without copying unchanged pixels on incremental updates.

### ✨ Modern Declarative Wizard Mode (`ani-wizard.json`) Alongside 100% Backwards-Compatible Edify
- **Zero-Dependency Embedded JSON / JSONC Parser & Logic Engine (`src/libs/ani_json.c`, `src/libs/ani_wizard_eval.c`):**
  - Supports RFC 8259 JSON plus developer-friendly `//` & `/* */` comments and trailing commas, UTF-8 `\uXXXX` + surrogate pairs, boolean condition evaluation (`visible_if`: `==`, `!=`, `>=`, `<=`, `>`, `<`, `~=`, `!`, `&&`, `||`, `(...)`), template interpolation (`{{key|fallback}}`), and POSIX-safe `install.env` (`export KEY='...'`) + classic `.prop` serialization.
- **Native Declarative Wizard Runtime (`src/ui/aui_wizard.c`, `src/main/aroma_ui.c`, `docs/examples/ani-wizard.json`):**
  - Automatically runs when `META-INF/com/google/android/ani-wizard.json` (or `aroma/ani-wizard.json`) is present in a ZIP — or callable from existing Edify scripts via `wizard("path/in/zip.json")` — while keeping classic 2013–2026 `aroma-config` scripts **100% untouched and backwards compatible**.
  - Supports `welcome`/`viewbox`, `textbox`/`agreebox`, `selectbox`/`radio`, `checkbox`, `menubox` (with `jump_to`), `slider`, `input`/`inputbox`, `summary`, `confirm`, `alert`, `filemanager`, `install`, and `reboot` pages, top-level shell `probes[]`, stack-based Back navigation, live 3-dot Appearance redraws, and automatic `BOOTMODE=1` Volume-Key rendering.
- **Host Unit Test Suite & JSONC Schema Linter (`tests/test_wizard_json.c`, `tests/test_edify.c`, `build.py`, `.github/workflows/build.yml`):**
  - Added strict `-std=c11 -Wall -Wextra -Werror` host C unit tests for both the Declarative Wizard engine and the modernized Edify parser/memory wrappers, plus `python build.py --check-config *.json` validation running automatically in GitHub Actions CI.

### 🛡️ Modernized Edify Engine & Memory Layer (`src/edify/`, `src/aroma_mem.h`, `src/libs/aroma_memory.c`)
- **Handwritten Zero-Overflow Edify Lexer & Recursive-Descent Parser (`src/edify/parser.c`, `src/edify/expr.c`):**
  - Replaced 104 KB of 2009 GNU Flex/Bison generated code (`lex.yy.c` + `parser.c`) with a clean, reentrant ~380-line C11 parser.
  - Eliminated the 2009 **1024-byte `string_buffer[MAX_STRING_LEN]` buffer overflow** (now dynamically grows up to 256 KB), added recursive AST cleanup (`FreeExpr()` in `aui_start()`, `include()`, `eval()`), guarded `argc` & bounds on all built-in operators, optimized `ConcatFn` to single-pass `memcpy`, and reset `line:col` counters cleanly on every nested `include()`/`eval()`.
- **Strict-Aliasing-Safe `aroma_mem.h` & Overflow-Checked `aroma_memory.c`:**
  - Replaced UB `#define free(x) aroma_free((void **)&x)` with a strict-aliasing-safe NULL-fast-path macro (`aroma_free_raw` + pointer clear), added integer-overflow-checked `aroma_calloc`, fixed OOM handling in `aroma_realloc`, replaced magic signal `18` with `SIGCONT`, and replaced the 2011 `/tmp/aroma-memory/<hex>` file-per-malloc debug tracker with a mutex-guarded in-memory hash table.

### 🧱 Modular Codebase Refactoring
- Broke up the three legacy monoliths (`aroma_ui.c` 170 KB, `aroma_controls.c` 99 KB, `aroma_filemanager.c` 95 KB) into clean, focused modules with zero behavioral regressions:
  - `src/ui/`: `aui_theme.c`, `aui_props.c`, `aui_pages.c`, `aui_wizard.c`, `aui_internal.h` + thin 280-line `src/main/aroma_ui.c` orchestrator.
  - `src/controls/`: `aroma_controls.c` (window manager), `aroma_dialogs.c` (modal dialogs & calibration), `aroma_appearance_ui.c` (live appearance hub & pickers), `aroma_controls_internal.h`.
  - `src/anf/`: `anf_fs.c` (FS ops, touch keyboard, editor, scanner), `anf_rescue.c` (ZIP inspector, Bootloop-Saver, logs, backups, diagnostics, net probe), `anf_internal.h` + streamlined `src/main/aroma_filemanager.c`.

### 🤝 Community Contributions & Recovery Hardening
- **DRM Dual-LM Split-Display & AOSP Recovery Master Takeover (PR #4 by `@ArKT-7`):** Auto-detects multi-connector/split-display DRM setups and cleanly handles DRM master takeover on stock/AOSP recoveries.
- **Tablet & High-Res UI / Font Scaling (PR #5 by `@ArKT-7`):** Balanced DP calculation for large/tablet panels plus live **UI Scale** and **Font Scale** pickers in `3-Dot → Appearance` (persisted in `.aroma-next.conf`).
- **Unmounted Recovery Storage Protection, Temp Cleanup & Seamless Reboot Flow (PR #6 by `@ArKT-7`):**
  - Uses `statfs()` (`ani_dir_is_mounted`) to skip unmounted `ramfs`/`tmpfs` stubs (`/sdcard`, `/cache`, `/data/media/0`) on AOSP recovery ramdisks when saving logs or `.aroma-next.conf`.
  - Cleans up `$TMPDIR` across every exit path in `update-binary` and skips `ui_print` pipe framing when `OUTFD=1` (direct stdout).
  - Tries `setprop sys.powerctl reboot[,target]` and `reboot` before raw kernel syscall fallback, suppresses `"AROMA Installer Terminated..."` during pending reboots, and keeps Recovery paused & display held until power-off so Recovery UI never flashes briefly before reboot.

### 📱 Android `BOOTMODE=1` Display, Brightness, Landscape & 64-Bit Stability Hardening
- **GPU-Accelerated `lockHardwareCanvas()` Presentation (`AniBridge.java`):** Switched `SurfaceControl` frame presentation from legacy CPU `lockCanvas(null)` to GPU `lockHardwareCanvas()` (`C-RGBA_8888` AFBC with hardware `acquireFence`, with automatic software fallback), eliminating Exynos/Tensor DPU horizontal scanline stripe artifacts during rapid touch/scroll interaction.
- **Keep-Awake WakeLock & Adaptive-Brightness-Safe Slider (`AniBridge.java`, `graph_android.c`, `aroma_settings.c`):** Acquires `PowerManager` `SCREEN_BRIGHT_WAKE_LOCK | ON_AFTER_RELEASE` so 15–30s Android display timeouts never cut off active sessions (with automatic `SurfaceControl` hide/restore on manual power-button screen-off), and routes the in-app brightness slider through `IDisplayManager.setTemporaryBrightness()` so Android Adaptive Brightness never resets user brightness (and seamlessly restores Android's brightness on exit).
- **Responsive 2-Column Landscape Sheets & 32×32 Tiled Rotation (`aroma_appearance_ui.c`, `aroma_control_button.c`, `aroma_controls.c`, `aroma_graph.c`):** Added automatic 2-column grid layout for the Appearance Hub and Menu sheets in Landscape (`90°`/`270°`), fixed `acbutton()`'s minimum-height floor so compact sheet buttons never overlap neighbors, added mutex-safe rotation + full double-buffer coherence + 32×32 cache-tiled 90°/270° blits, and clipped bottom-sheet slide animations cleanly to sheet bounds.
- **64-Bit Safety & Thread Hardening (`Android.mk`, `aroma_controls_internal.h`, `aroma_control_threads.c`):** Enforced `-Werror=implicit-function-declaration -Werror=int-conversion` across both `arm64-v8a` and `armeabi-v7a` (eliminating 64-bit pointer truncation in Live Pickers & Dialogs), made control-thread refcounting atomic before `pthread_create()` to prevent fast-close UAF races, and added async-signal-safe crash logging to `/dev/tmp/ani-crash.log`.

---

## [V26.12-RC4] — 2026-12-02

### 🚀 Universal Root-App Launching & Automatic 1-Tap Recovery Handover
- **Every ANI ZIP Now Launches Directly Inside Magisk, KernelSU & APatch Manager:**
  - Added self-cleaning `module.prop` + `SKIPUNZIP=1` `customize.sh` Universal Root-App Bridge to **`AROMA-Next-Demo.zip`** and **`AROMA-Next-Filemanager.zip`** (and automatically injected into all `anykernel3` & `installer` projects via **`Miustone/aroma-next-action@v1` `v1.0.5`**!).
  - Flash **custom kernels (`AnyKernel3`), `ANI-Root-AIO`, `ANI-DFE-RO2RW`, `AROMA-Next-Demo.zip`, and `AROMA-Next-Filemanager.zip`** straight from Magisk / KernelSU / APatch Manager with full 60–120Hz Touch GUI + Stereo Speaker Audio — zero extra kernel-flasher app needed and zero stub modules left behind!
- **New Native Edify `handover_to_recovery([title [, desc [, auto_reboot]]])` (`src/main/aroma_ui.c`, `src/main/aroma.c`, `assets/.../update-binary`):**
  - Lets recovery-required operations (like live `super` / `RO2RW` writes or Custom ROMs) be configured comfortably in Android's Touch GUI (`BOOTMODE=1`), then stages `.handover.anipreset` + `.handover.zip` + `/cache/recovery/openrecoveryscript` and cleanly reboots (`setprop sys.powerctl reboot,recovery`) into TWRP / OrangeFox / PitchBlack / AERA Recovery.
  - On Recovery boot, `update-binary` automatically detects the one-shot handover preset, replays every choice unattended via `--preset`, cleans up the temporary handover files, and reboots back to Android!
- **New Edify Environment Queries:** Added `ini_get("bootmode")` (`"1"` in booted Android, `"0"` in Recovery) and `ini_get("android_gui")` (`"1"` when Android `SurfaceControl` Touch GUI is active).
- **Frame Mirror Close Marker (`src/libs/graph_drm.c`, `docs/FRAME-MIRROR.md`, PR #3 by `@jeanrivera`):** Zeroes the 24-byte `aroma_mirror_header` in `ag_drm_mirror_close()` before closing the mirror file so host-side screen recorders (e.g. AERA Recovery) cleanly fall back to their own UI after ANI's exit fade instead of staying stuck on a black frame.

---

## [V26.12-RC3] — 2026-12-02

### 🚀 Breakthrough Feature: Full Native Touch GUI + Stereo Speaker Audio Inside Booted Android (`BOOTMODE=1` — Magisk / KernelSU / APatch!)
- **Bye-bye mandatory Volume-Key menus!** Flashing *any* AROMA-Next ZIP inside **Magisk Manager**, **KernelSU / Next / SukiSU**, or **APatch Manager** on **Android 10–17+ (API 29–37+)** now launches the **full 60–120Hz Material 3 Touch GUI + Stereo Speaker Audio** directly on top of Android — with zero companion app required!
- **Embedded 6.8 KB Pure-Public-API Android Bridge (`android-bridge/src/com/aroma/next/AniBridge.java`, `src/libs/ani_bridge_dex.h`, `src/libs/graph_android.c`):**
  - Embedded directly inside `aroma_installer` so every existing & downstream `aroma-next-action` project gets Android Touch GUI automatically without bundling extra files.
  - Presents a top-layer `SurfaceControl` (`PixelFormat.RGBA_8888`, ~3–4 ms per 1440×3120 frame on Pixel 7 Pro / Android 17), maps a shared `mmap` framebuffer, and queries real panel metrics & refresh rate via `DisplayManagerGlobal`.
  - Plays all **5 UI Sound Packs** (`.ogg` & `.wav` + Boot-Chime + interactive feedback) natively through Android's **`AudioTrack`** (`USAGE_MEDIA` + `CONTENT_TYPE_SONIFICATION`) straight out of internal stereo speakers (verified live on Pixel 7 Pro Tensor AoC `AMixSPKR`!).
  - **Exclusive Input Capture (`EVIOCGRAB` in `src/libs/input/input_driver.c`):** Exclusively grabs touchscreen & key `evdev` streams while ANI is open so zero taps or volume clicks leak to Magisk/KSU/APatch underneath — automatically released by the kernel on exit or crash, plus `IPowerManager.userActivity` keep-awake heartbeats and async-signal-safe crash teardown.
  - **Zero-Failure In-Process Fallback (`src/main/aroma.c`, `aroma-mod-lib.sh`, `assets/.../update-binary`):** Automatically falls back to the native Volume Key Selector on Android <10, screen-off/headless installs, or when `AROMA_FORCE_VOLKEY=1` / `--preset` is set. Restores `BOOTCLASSPATH` from `/init.environ.rc` automatically when launched from stripped `ksud`/`apd` environments.

### Polish & Fixes
- **Accurate Local Status-Bar Clock & Log Timestamps (`AniBridge.java`, `graph_android.c`, `aroma_ui.c`, `aroma_log.c`):** Passes exact device timezone offset (including DST) from Android `TimeZone.getDefault()` to ANI (`TZ` + `gmtime_r`) so the top status bar clock and `/sdcard/ANI/` logs always display exact local time worldwide instead of UTC.
- **Stay-Open Appearance Menu on Screen Rotation (`src/controls/aroma_controls.c`):** Rotating the screen via `3-Dot → Appearance → Screen Rotation` (or `Vol+` + `Vol-` 3s hold) now redraws the active screen in the new orientation and immediately re-opens the Appearance menu in place so you can cycle `0° → 90° → 180° → 270°` effortlessly.
- **Refined Subtle Haptic Feedback (`src/libs/aroma_input.c`):** Tuned `FF_PERIODIC` (`0x5000` → `0x2C00`, 8 ms min floor) and `FF_RUMBLE` (`0x6000`/`0x4000` → `0x3C00`/`0x2800`) for crisper, gentler tactile taps on Pixel `cs40l26` LRA and Qualcomm haptic motors.
- **Thread-Safe ZIP Resource Reads (`src/libs/aroma_zip.c`):** Added `pthread_mutex_t` synchronization to `az_readmem`, `az_extract`, and `az_entry_exists` to prevent concurrent `lseek` races between the UI thread and background audio decoding thread.
- **Single Boot-Chime Per Launch (`src/main/aroma_ui.c`):** Deduplicated `boot` chime across `splash()` + `anisplash()` so scripts containing both play the boot chime cleanly once.

---

## [V26.12-RC2] — 2026-12-02

### Added & Improved
- **True Full-Screen + Touch Rotation (`0° / 90° / 180° / 270°`, `src/libs/aroma_graph.c`, `src/libs/aroma_input.c`, `src/libs/input/input_device.c`, `src/main/aroma_ui.c`, `src/controls/aroma_controls.c`):**
  - Replaced touch-only rotation with **complete display + UI + touch rotation** — switching to `90°` or `270°` dynamically swaps logical dimensions (`agw()`/`agh()`) so every Material 3 screen, `ANF`, status bar, and touch keyboard reflows natively into **full Landscape mode**, with upright rotated PNG screenshots and exact inverse touch coordinate mapping.
  - Switchable live via **`3-Dot → Appearance → Screen Rotation`** or by holding **`Vol+` + `Vol-`** simultaneously for 3 seconds (persisted in `.aroma-next.conf`).
- **5 Live UI Sound Packs, Native Ogg Vorbis (`stb_vorbis`), ALSA Mixer Unmute & USB-C Audio Hotplug (`src/libs/aroma_audio.c`, `libs/stb_vorbis/stb_vorbis.c`, `assets/.../aroma/sounds/`):**
  - Added unified 10-event naming (`boot`, `tap`, `select`, `deselect`, `back`, `key`, `ok`, `warn`, `done`, `shutter`) across all UI controls + **5 selectable packs** (`AROMA-Next Signature`, `Google Pixel`, `MIUI Nature`, `Razer Gaming`, `Console Retro`, plus `Silent`).
  - Always-visible `Sound Pack` picker in `3-Dot → Appearance` with instant tap-to-preview and automatic 2-second **USB-C Audio hotplug re-probing** (works live on Pixel Tensor `CONFIG_SND_USB_AUDIO=y` when a USB-C DAC/headset is connected).
- **Pixel Tensor `cs40l26` Haptic Support (`src/libs/aroma_input.c`):**
  - Extended Tier-1 `evdev EV_FF` probing with **`FF_PERIODIC` (`FF_SINE`)** alongside `FF_RUMBLE` so Google Pixel 7/8/9/10 Cirrus Logic `cs40l26_input` linear haptic actuators work natively in Custom Recovery.
- **Beginner-Friendly `README.md` & `XDA_THREAD.txt` + Complete `WIKI.md`:**
  - Rewrote `README.md` and `XDA_THREAD.txt` to highlight all post-2013 AROMA upgrades upfront in plain English, while documenting all technical/developer specs in `WIKI.md`.

---

## [V26.12-RC1] — 2026-12-01

### 🚀 Highlights (Welle 1 + Welle 2)
1. **Interactive `inputbox(...)` in BOTH `BOOTMODE=0` (Touch QWERTY) & `BOOTMODE=1` (Native Volume Key Text Editor):**
   - Full interactive Volume-Key Quick Menu (`Keep Current / Default`, 2-level group→char `Edit Text`, `Clear`, `Go Back`) plus `--preset` / `AROMA_PRESET` unattended fast-path.
   - Live `inputbox(...)` + `summary(...)` showcase added to `AROMA-Next-Demo.zip`.
2. **Persistent User Preferences, Brightness Slider, 3-Tier Haptics & Touch Rotation Override:**
   - Theme, Accent, Font, Transition, Haptics, UI Sounds, and Touch Rotation are automatically persisted in `/sdcard/.aroma-next.conf` (fallbacks `/data/media/0/.aroma-next.conf`, `/data/adb/aroma-next.conf`) and restored on launch across both `ANI` and `ANF`.
   - **OLED-Safe Brightness Slider (`5%` floor)** via `/sys/class/backlight/*` (fallback `/sys/class/leds/lcd-backlight`), auto-hidden when unsupported.
   - **3-Tier Haptics Probing** (`evdev EV_FF` `FF_RUMBLE` → `/sys/class/leds/vibrator` → `/sys/class/timed_output/vibrator/enable`) with subtle 10–15 ms slider/button impulses and auto-hidden `Haptics: ON/OFF` toggle.
   - **Touch Rotation Override (`0° / 90° / 180° / 270°`):** Available both in `3-Dot → Appearance` and via hardware combo **`Vol+` + `Vol-` held simultaneously for 3s** (ideal for tablets/ports with rotated touch coordinates; preserves `Vol-Down + Power` screenshots).
3. **Zero-Dependency UI Sound Engine, 5 Live Sound Packs & ALSA Mixer Unmuting (`src/libs/aroma_audio.c`, `libs/stb_vorbis/stb_vorbis.c`, `assets/.../aroma/sounds/`):**
   - Pure Linux kernel ALSA PCM + Control Mixer ioctls (`<sound/asound.h>` on `/dev/snd/pcmC*D*p` & `/dev/snd/controlC*`, zero external `.so` dependencies) with conservative speaker unmuting, native **Ogg Vorbis (`.ogg`)** decoding via public-domain `stb_vorbis`, and 16-bit PCM **`.wav`** playback.
   - Unified 10-event UI sound naming standard (`boot`, `tap`, `select`, `deselect`, `back`, `key`, `ok`, `warn`, `done`, `shutter`) wired automatically across splashes, buttons, menus, checkboxes, radios, sliders, touch keyboard, alerts, screenshots, and install completion — plus `sound(...)` & `ini_get("sound_pack")` in Edify.
   - Ships with **5 selectable Sound Packs** (**`AROMA-Next Signature`**, **`Google Pixel`**, **`MIUI Nature`**, **`Razer Gaming`**, **`Console Retro`**, plus **`Silent`**) in `3-Dot → Appearance → Sound Pack` with instant tap-to-preview and persistent saving in `.aroma-next.conf`.
4. **USB-C LAN / Ethernet Network Support for Online Modules (`src/main/aroma_net.c`, `net_status()`, `require_network()`, `aroma_net_check`):**
   - Detects and brings up wired USB-C LAN / Ethernet adapters (`eth*`, `usb*`, `enx*`, `enp*`, `rndis*`) via DHCP + fallback DNS in Recovery, and verifies real internet connectivity via non-blocking TCP probe (`1.1.1.1:443` / `8.8.8.8:53`).
   - If USB-C LAN is unavailable or unsupported by the recovery kernel, `require_network(...)` displays an unmistakable prompt instructing the user that they **MUST install in Android App Mode (`BOOTMODE=1` — Magisk / KernelSU / APatch Manager)** where Wi-Fi / Mobile Data is active.
5. **1-Tap `.anipreset` Export/Reload, `summary(...)` Pre-Flash Review & `--check-config` Edify Linter:**
   - Export/reload wizard choices via `3-Dot → Presets (.anipreset)` or `preset_save(...)` / `preset_load(...)` (compatible with `BOOTMODE=1 --preset`, automatically filtering secret/internal props).
   - Material 3 `summary(title, desc, ico [, prop_list])` pre-flash review card (plus `BOOTMODE=1` console summary).
   - Static Edify config linter (`python build.py --check-config ...` and automatic CI check in `Miustone/aroma-next-action@v1`).
6. **DRM/KMS Auto-Watchdog & Upgraded ANF Rescue Toolkit:**
   - **DRM/KMS First-Commit Watchdog (~1800 ms):** Prevents infinite black-screen hangs on broken vendor DRM drivers — logs full diagnostics to `/tmp/ani-drm.log` and exits cleanly with code `77` (`AROMA_EXIT_NO_DISPLAY`) for instant `--volkey` fallback.
   - **ANF Built-in Log Viewer & Exporter:** View `/tmp/recovery.log`, live `dmesg`, and `/sys/fs/pstore/console-ramoops*` with `<#EF5350>` ERROR / `<#FFA726>` WARN highlighting + 1-tap export to `/sdcard/ANI/Logs/`.
   - **ANF Partition / Slot Info Card & 1-Tap Raw Boot Backup:** Inspect A/B slots, free `/data` & `/sdcard` capacity, and dump raw `boot`, `init_boot`, and `dtbo` images into `/sdcard/ANI/Backups/<slot>_YYYYMMDD_HHMMSS/`.
   - **ANF Network / USB-C LAN Probe** directly in `Tools`.

### Also Included from RC6 Prep
- **Native `inputbox(...)` Edify Touch Keyboard Control** (`src/main/aroma_ui.c`, `src/main/aroma_filemanager.c`, `src/main/aroma_volkey.c`).
- **Opt-In Frame Mirror Export for Host-Side Screen Recording** (`src/libs/graph_drm.c`, `src/main/aroma.c`, `docs/FRAME-MIRROR.md`, PR #2 by `@jeanrivera`), hardened with `SIGPIPE` ignore, ping-pong buffer selection, and `<= 4096` dimension bounds.
- **Automated Downstream Companion Rebuilds:** `trigger-downstream` workflow job dispatches companion repos built with `Miustone/aroma-next-action@v1` on every `V*` tag release.

---

## [V26.11-RC5] — 2026-11-27

### 🚀 Biggest Highlights from RC4 → RC5
1. **New `AMOLED Modern` Material 3 You Default Theme + 17 Redesigned Icons + 8 Live Accent Colors:** Pure `#000000` OLED black canvas, unified rounded Material 3 cards across every screen (`viewbox`, `menubox`, `selectbox`, `checkbox`, `checkopt`, `textbox`, `slider`, bottom navigation bar, dialogs, and bottom sheets), native **Monochrome White** default highlight, **8 Live Accent Colors** (`Theme Default`, `Pixel Blue`, `Monochrome White`, `Emerald Green`, `Crimson Red`, `Warm Amber`, `Electric Violet`, `Ice Cyan`, plus `#RRGGBB` hex support), and **17 crisp 4×-supersampled Material 3 You icons**. All 7 classic themes (`Black & White`, `ICS`, `MIUI 4`, `MIUI`, `TouchWiz`, `Franzyroy`, `Generic`) remain 100% preserved.
2. **1-Tap Stay-Open Live Appearance Hub (`3-Dot → Appearance` & `live_appearance(...)`):** Unified Material 3 Bottom Sheet hub for **Theme**, **Accent Color**, **Font**, and **Transition** — tapping any option previews & applies it **live in-place** without closing the sheet or losing your scroll position until you tap **Done**.
3. **Slim Android-Style Top Status Bar (Punch-Hole Safe):** Always-visible top bar displaying the live system clock on the left and active A/B slot + battery level (`Slot A • 92%+`, supporting both `/proc/cmdline` and Android 13–16+ `/proc/bootconfig`) on the right — leaving the center camera cutout completely clear.
4. **Lossless PNG Screenshots (`Vol-Down + Power`):** Replaced legacy ~9 MB uncompressed BMP dumps with crisp lossless PNG encoding via vendored **`libpng 1.6.59`** (~200–420 KB per QHD+ screenshot, saved cleanly to `/sdcard/Pictures/AROMA-Next/AROMA-Next-NNN.png`).
5. **New Interactive `slider(...)` Edify Control:** Touch-draggable Material 3 slider card + `[-]` / `[+]` fine-tuning pills in Recovery (`BOOTMODE=0`) and automatic Volume Key stepper in `BOOTMODE=1`, writing exact values to `.prop` files (ideal for kernel frequencies, ZRAM size, audio gain, DPI, etc.).
6. **Upgraded `AROMA-Next-Filemanager` (`ANF`) Recovery Toolkit:** Added **Bootloop-Saver** (*Disable ALL / Re-Enable ALL Modules* in one tap), **ZIP Inspector & Extractor** (`minzip`), **Quick Reboot Menu** (*System / Recovery / Bootloader / Fastbootd*), **Backup `/tmp/recovery.log`**, and **Export Hardware Diagnostics** (`/sdcard/AROMA-Next-Diagnostics.txt`), plus streamlined Material 3 pill tabs and rounded path bar.
7. **Upgraded `BOOTMODE=1` Volume Key Selector (`Go Back` + `--preset`):** Added step-back navigation (`<- Go Back` + `VOL-` long-press ≥ 600ms) and unattended `--preset <file>` / `AROMA_PRESET` replay support, plus new Edify helpers `is_volkey()`, `accent(...)`, `live_appearance(...)`, and `ini_get("volkey" | "accent" | "theme" | "slot")`.
8. **Critical Touch Scrolling & Engine Fixes:** Fixed Linux Multitouch Protocol Type-B touch scrolling on modern OLED panels (e.g. Pixel 7 Pro `synaptics_tcm_touch`), added a 256-entry mutex-protected touch FIFO queue, added automatic CRLF stripping for Windows-authored Edify configs, expanded About/Alert/Confirm text buffers to `2048` bytes, and fixed `ini_get("icon_next")` bounds checking.
9. **New Companion Ecosystem Repositories:**
   - **[AROMA-Next-AnyKernel3](https://github.com/Miustone/AROMA-Next-AnyKernel3):** Official custom-kernel template built on top of `osm0sis/AnyKernel3` for Android 10–16+ GKI 2.0 & Non-GKI kernels (live touch configuration in Recovery + automatic Volume Key configuration in Kernel Flasher apps).
   - **[aroma-next-action](https://github.com/Miustone/aroma-next-action):** Reusable GitHub Action (`uses: Miustone/aroma-next-action@v1`) that downloads official ANI binaries & UI assets and packages flashable ZIPs in CI without committing binaries.

### Added & Changed
- **Material 3 You / AMOLED Modern Engine (`src/controls/`, `assets/.../themes/amoled/`, `assets/.../icons/`):**
  - Added `themes/amoled/theme.prop` (pure `#000000` OLED black, `#12121A` cards, `#1B1B26` elevated controls, `#EAEAEA` Monochrome White native highlight) and made `amoled` the default across Base, Magisk, Filemanager, Demo, and AnyKernel3 templates.
  - Replaced all 17 legacy 2011 icons with 4×-supersampled 192×192 Material 3 You icon badges and 96×96 navigation icons; switched header/dialog icon blitting to proportional `apng_stretch`.
  - Redesigned `acmenu`, `acopt`, `accheck`, `acchkopt`, `actext`, `acbutton`, `imgbtn`, `aw_alert`, `aw_confirm`, `aw_textdialog`, `aw_showmenu`, `aw_themes_submenu`, `aw_live_picker_loop`, and `AROMA_VIEWBOX` with unified Material 3 rounded cards, centered Hero `viewbox`, crisp M3 checkboxes/radios, and Material 3 Tall Modal Bottom Sheets when `amoled` is active.
- **Lossless PNG Screenshots (`src/libs/aroma_png.c`, `src/libs/aroma_graph.c`):**
  - Implemented `apng_save_rgb565()` using vendored `libpng 1.6.59` and switched `ag_takescreenshoot()` from 9 MB `.bmp` to ~250 KB lossless `.png` in `/sdcard/Pictures/AROMA-Next/`.
- **Interactive `slider(...)` Control & New Edify Functions (`src/controls/aroma_control_slider.c`, `src/main/aroma_ui.c`, `src/main/aroma_volkey.c`):**
  - Added `slider(title, desc, icon, prop, key, min, max, step, default, unit)` with touch drag, `[-]`/`[+]` fine-tuning, and `BOOTMODE=1` Volume Key stepping.
  - Added `is_volkey()`, `accent(name_or_hex)`, `live_appearance(mode, title, desc, icon)`, and `ini_get("volkey" | "accent" | "theme" | "slot")`.
- **Top Status Bar & `ANF` Power Tools (`src/main/aroma_ui.c`, `src/main/aroma_filemanager.c`):**
  - Added punch-hole-safe top status bar (clock left, `Slot A/B • XX%+` right via `/proc/cmdline` + `/proc/bootconfig` + `/sys/class/power_supply/*`).
  - Added Bootloop-Saver (*Disable ALL / Re-Enable ALL Modules*), `minzip` ZIP Inspector & Extractor, Quick Reboot (*System / Recovery / Bootloader / Fastbootd*), `/tmp/recovery.log` backup, and Hardware Diagnostics export to **ANF**.
- **`BOOTMODE=1` Volume Key Back Navigation & Presets (`src/main/aroma_volkey.c`, `src/main/aroma.c`):**
  - Added `<- Go Back` option and `VOL-` long-press (≥ 600ms) back navigation across interactive prompts plus `--preset <file>` / `AROMA_PRESET` non-interactive replay.

### Fixed
- **Automatic Structured Install Logging (`/sdcard/ANI/<ProjectName>/`) in `BOOTMODE=0` & `BOOTMODE=1` (`src/main/aroma_log.c`, `src/main/aroma_installer.c`, `src/main/aroma_volkey.c`, `src/main/aroma_ui.c`, `aroma-mod-lib.sh`):**
  - Automatically saves a comprehensive, timestamped install log (`<ProjectName>_YYYYMMDD_HHMMSS.log`) under `/sdcard/ANI/<ProjectName>/` (with `/data/media/0/ANI/`, `/storage/emulated/0/ANI/`, `/cache/ANI/`, and `/tmp/ANI/` fallbacks) containing full device/slot/root-manager diagnostics, all `$AROMA_TMP/*.prop` selections, pre-install `exec(...)` probes, Volume Key wizard transcripts, live `ui_print`/installer output, and final exit status.
  - Works seamlessly across **Recovery Touch GUI (`BOOTMODE=0`)**, **Recovery VolKey Fallback (`EXIT 77`)**, and **Magisk / KernelSU / APatch App (`BOOTMODE=1`)** via live `ui_print` teeing and chained `EXIT` trap finalization in `aroma-mod-lib.sh` — with zero changes required in downstream modules.
  - Added a **`Save Logs`** button directly to post-install completion screens (`checkviewbox` / `viewbox` "Installation Complete" screens) alongside the `install(...)` finish screen, and fixed the legacy 2013 `ai_dump_logs()` bug where error dialogs displayed `"Install Logs has been saved..."`.
- **Fixed Linux MT Protocol Type-B Touch Scrolling (`src/libs/input/input_translate/translate_touch.c`, `src/libs/aroma_input.c`):** Prevented premature synthetic `MOUSEUP` during active single-finger drags on Type-B OLED touchscreens (e.g. Pixel 7 Pro `synaptics_tcm_touch`), enabled single-axis touch movement reporting, and added a 256-entry mutex-protected touch event FIFO queue.
- **Fixed Classic Theme Isolation on Live Accent Changes (`src/main/aroma_ui.c`):** Automatically resets custom accent overrides to `"default"` when switching away from `amoled` so classic 9-patch themes keep their native PNGs intact.
- **Fixed CRLF Edify Script Parsing & Buffer Limits (`src/main/aroma_ui.c`, `src/controls/aroma_controls.c`):** Added `aui_strip_cr()` before Edify lexical scanning, expanded `aw_about_dialog()`, `aw_alert()`, and `aw_confirm()` text buffers to `2048` bytes, and fixed `ini_get("icon_next")` bounds checking.

---

## [V26.11-RC4] — 2026-11-26

### 🚀 Biggest Highlights from RC3 → RC4
1. **Built-In Native `BOOTMODE=1` Volume Key Selector (ONE `aroma-config`, Zero MMT-Extended!):** Module developers no longer have to maintain two separate installers. Write **one** `aroma-config` and get the full **60–120Hz Touch GUI** in Custom Recovery (`BOOTMODE=0`) **AND** an automatic, native C **Volume Key Selector** inside **Magisk, KernelSU, and APatch** (`BOOTMODE=1`) — complete with 48-column UTF-8 word-wrapping, multi-line descriptions, runtime `AROMA_TMP`, and automatic `/sbin/sh` → `/system/bin/sh` handling.
2. **Integrated AROMA-Next-Filemanager & Root Module Manager:** Built straight into the shared binary (**3-Dot Menu → `Filemanager`** OR standalone **`AROMA-Next-Filemanager.zip`**) with 4 inline tabs (`Modules | Storage | System | Tools`), Magisk/KSU/APatch module management, `[RW]`/`[RO]` partition remounting, built-in **Touch QWERTY Keyboard**, and **Text Line Editor**.
3. **Google Sans Default + 7 Modern Fonts & Live Themes/Transitions Hub:** Official **Google Sans** (SIL OFL) default + 6 more modern open-source fonts, streamlined 3-Dot Menu (`About → Themes → Filemanager → Exit → Back`), and live switching of **7 Themes**, **7 Fonts**, and **5 VSYNC-locked 60–120Hz Transitions** (`Fade` default, `Slide`, `Stack`, `Zoom`, `None`) without restarting.
4. **Modern HiDPI Splash & Clean 4-ZIP Release Split:** Crisp 920×360 HiDPI **AROMA-Next-Installer** splash with classic echo-pulse nostalgia animation, clutter-free **Base Installer ZIP**, dedicated **`AROMA-Next-Demo.zip`**, **`AROMA-Next-Filemanager.zip`**, and **`AROMA-Next-Magisk-Template.zip`**.
5. **Major Stability Fixes & Full `WIKI.md`:** Squashed two long-standing upstream AROMA engine bugs (`pleasewait()` font deadlock and `key_pressed[888]` out-of-bounds crash on touch/screenshots), added async-signal-safe `SIGCONT` crash guards so Recovery never freezes, and published the complete **[WIKI.md](WIKI.md)** developer guide.

### Added & Changed
- **Native Volume Key Engine for `BOOTMODE=1` & `EXIT 77` (`src/main/aroma_volkey.c`, `src/main/aroma.c`, `src/main/aroma_ui.c`, `aroma-mod-lib.sh`):**
  - Renders `viewbox`, `checkviewbox`, `textbox`, `agreebox`, `menubox`, `selectbox`, `checkbox`, `form`, `alert`, `confirm`, and `textdialog` natively via Linux `/dev/input/event0..63` (`KEY_VOLUMEUP` / `KEY_VOLUMEDOWN`, 120ms debounce) with 1:1 `.prop` output parity.
  - Added CLI modes `--volkey`, `--config-only`, and `--plain` (supporting both Magisk `OUTFD` pipes and KernelSU/APatch `stdout`), plus `AROMA_VK_STDIN=1` for automated ADB testing.
  - Added 48-column UTF-8-safe word-wrapping with continuation indentation and multi-line item descriptions so Magisk/KSU/APatch consoles never clip text horizontally.
  - Added runtime `aroma_tmp_dir()` (`/tmp/aroma` in Recovery, `/dev/tmp/aroma` or `$AROMA_TMP` on booted Android), exported `AROMA_VOLKEY=0|1` to helper scripts, and added automatic `/sbin/sh` → `/system/bin/sh` + `/tmp/aroma/` path rewriting in `AROMA_EXEC`.
  - Added one-line `aroma_run_config_if_needed` and `aroma_progress` helpers to `magisk-template/META-INF/com/google/android/aroma-mod-lib.sh` and wired `EXIT 77` in `update-binary` to fall back cleanly to `aroma_installer --volkey`.
- **Google Sans Default & Live Font Switcher (`src/controls/aroma_controls.c`, `src/main/aroma_ui.c`, `assets/.../ttf/`):**
  - Set official SIL OFL **Google Sans** (`GoogleSans-Regular.ttf` v14.000) as the new default font across installer, Magisk template, Filemanager, and Demo configs.
  - Bundled 7 open-source modern fonts: **Google Sans**, **Roboto**, **Inter**, **Plus Jakarta Sans**, **Outfit**, **Ubuntu**, and **JetBrains Mono** (all paired with `DroidSansFallback.ttf` for full Unicode/CJK coverage).
  - Added **Themes** hub in the streamlined 3-Dot Menu (`About` → `Themes` → `Filemanager` → `Exit` → `Back`) bundling **Select Theme**, **Select Font**, and **Transitions** (**Fade** default, **Slide**, **Stack**, **Zoom**, **None** — all 60–120Hz VSYNC-locked) without restarting or losing selections.
- **Integrated AROMA-Next-Filemanager & Root Module Manager (`src/main/aroma_filemanager.c`, `filemanager-template/`):**
  - Built directly into the shared AROMA-Next engine (reusing 64-bit DRM/KMS, 60–120Hz animations, Touch, Themes, and Fonts with zero duplicated C code).
  - Accessible both directly from the **3-Dot Menu → Filemanager** inside any installer AND as a standalone flashable **`AROMA-Next-Filemanager.zip`** via the new `filemanager()` Edify command.
  - Unified inline **Modules / Storage / System / Tools** top bar with crisp active tab highlight (accent bar + bold + focus) and 1:1 matched installer bottom navigation bar (including vertical 3-dot icon).
  - **Root Module Manager (`/data/adb/modules`):** Inspect installed Magisk / KernelSU / APatch modules (`module.prop` metadata + live `ACTIVE` / `DISABLED` / `REMOVE PENDING` / `UPDATE PENDING` status), toggle enable/disable, mark for removal, delete immediately, browse module files, or edit `module.prop` / `system.prop`.
  - **Full Storage & System File Browser:** Browse `/sdcard`, `/data`, `/`, and system partitions (`/system`, `/vendor`, `/product`, `/system_ext`, `/odm`) inline with live `/proc/mounts` `[RW]` / `[RO]` detection, safe `Remount Partition RW` helper, recursive Copy / Cut / Paste / Delete, Rename, `chmod`, Properties, built-in **Touch QWERTY Keyboard**, and built-in **Text Viewer & Line Editor**.
- **Modern HiDPI Splash, 4-ZIP Release Split & Full Developer Wiki (`assets/.../splash/`, `demo-template/`, `build.py`, `.github/workflows/build.yml`, `WIKI.md`):**
  - Redesigned `sample.png` and `splash/a1..a6.png` at 920×360 HiDPI with modern **AROMA-Next-Installer** Google Sans branding and the iconic AROMA nostalgia echo animation + automatic proportional HiDPI scaling in `AROMA_SPLASH` / `AROMA_ANISPLASH`.
  - Replaced legacy 2013 demo clutter in `AROMA-Next-Installer.zip` with a sleek, minimal Base Installer template and separated **`AROMA-Next-Demo.zip`** (`demo-template/`) for full feature showcases.
  - Published the complete **[WIKI.md](WIKI.md)** covering `BOOTMODE=0` vs. `BOOTMODE=1`, every Edify widget, module/ROM/kernel creation, Filemanager features, and troubleshooting.

### Fixed
- **Fixed `key_pressed[KEY_MAX + 1]` Out-of-Bounds Memory Corruption (`src/libs/aroma_input.c`):** Expanded `key_pressed` from 768 bytes to `1024` slots with strict bounds checks so virtual touch (`evtouch_code=888`) and window message (`atouch_message_code=889`) codes never corrupt `.bss` memory or trigger `SIGSEGV` (`ERROR: 139`).
- **Fixed `pleasewait()` Deadlock Before First Screen (`src/libs/aroma_graph.c`, `src/main/aroma_ui.c`):** Called `aui_ensure_ready()` before `ag_setbusy_withtext()` and replaced the infinite `while (!ag_fontready(0))` spinlock in `ag_copybusy()` with a safe early return.
- **Fixed Zoom Back Crash & Screenshot Thread Safety (`src/libs/aroma_graph.c`):** Clipped `ag_draw_strecth_ex` destination bounds and guarded `ag_takescreenshoot()` shutter flash with `ag_refreshlock = 1`.
- **Added Async-Signal-Safe Crash Guards (`src/main/aroma.c`):** Registered `SIGSEGV`/`SIGBUS`/`SIGABRT`/`SIGFPE`/`SIGILL`/`SIGTERM` handlers that immediately send `SIGCONT` to paused recovery ancestors so Custom Recovery can never remain frozen.

---

## [V26.11-RC3] — 2026-11-25

Focus: Full modernization of all vendored C libraries (`zlib`, `libpng`, `FreeType`, `minutf8`), buttery-smooth 60/90/120Hz+ VSYNC-locked animations via direct DRM backbuffer NEON blitting, Theme dialog UI polish, and repository cleanup.

### Changed & Upgraded
- **Vendored Core Libraries (`include/` & `libs/`):**
  - **zlib:** Upgraded `1.2.5.2-motley` (2011) → **`1.4`** (2026), replacing legacy 32-bit ARM assembly with clean C11 sources.
  - **libpng:** Upgraded `1.2.46` (2011) → **`1.6.59`** (2026) with native ARM64 & ARM32 NEON C intrinsics (`libs/png/arm/`), official `pnglibconf.h`, and migrated `src/libs/aroma_png.c` (`apng_load` / `apng_loadfont`) to libpng 1.6 accessor APIs (`png_get_*`).
  - **FreeType:** Upgraded `2.4.10` (2012) → **`2.15.0`** (2026) with updated module configuration (`autofit`, `truetype`, `cff`, `psaux`, `psnames`, `pshinter`, `sfnt`, `smooth`, `raster`), subpixel LCD filtering enabled, and fixed off-by-one glyph-cache bounds checks in `src/libs/aroma_freetype.c`.
  - **minutf8:** Rewrote `libs/minutf8/minutf8.c` / `include/minutf8.h` as a clean RFC 3629-compliant UTF-8 decoder (full 1–4 byte `U+0000..U+10FFFF` Unicode range, safe `U+FFFD` recovery on malformed bytes instead of truncating remaining text, and fixed an out-of-bounds write in `utf8_dec_ex()`).
  - Synchronized source lists in `Android.mk` and `build.py`.
- **Smooth 60/90/120Hz+ Window Animations & Direct DRM Backbuffer Pipeline (`src/libs/graph_drm.c`, `src/libs/aroma_graph.c`, `src/controls/aroma_controls.c`):**
  - Eliminated the slow uncached/write-combining DRM dumb-buffer read (`memcpy(maps[1], maps[0])`) on alternating frames and bypassed the redundant 18 MB intermediate `ag_bf32` copy by blitting RGB565 directly to the active DRM backbuffer (`ag_drm_backbuf()`) in a single ARM NEON pass.
  - Replaced legacy 5-frame linear animations and upfront multi-canvas pre-allocation freezes with monotonic time-based cubic ease-out VSYNC-locked transitions (scaling smoothly to 60Hz, 90Hz, and 120Hz+ panels).
  - Stopped the idle background refresh thread from competing with animations when neither the busy bar nor text caret is active; fixed height-clipping typo in `ag_draw_strecth` / `ag_draw_strecth_ex`.
- **UI Polish (`src/controls/aroma_controls.c`):**
  - Swapped button order in the **Select Theme** dialog so **Back** is on the left and **OK** is on the right, matching all other installer screens.
- **Repository Housekeeping:**
  - Replaced legacy 2013 `README` file with a standard Apache 2.0 `LICENSE` file (auto-detected by GitHub) and updated license links in `README.md`.
  - Removed tracked `out/out_folder.txt` placeholder (`out/` is generated automatically by CI and `build.py`).

---

## [V26.11-RC2] — 2026-11-24

Focus: AERA Recovery / Qualcomm `msm_drm` release promotion, visual README showcase, and legacy repository cleanup.

### Changed & Added
- **Documentation (`README.md`):**
  - Redesigned `README.md` with a centered hero header, live GitHub Actions / Release / Download badges, and a directly visible 7-step clickable screenshot gallery (using fast `screenshots/thumbs/` previews linked to full-resolution PNGs).
  - Highlighted **AERA Recovery** support (Qualcomm `msm_drm` Dual-LM Source-Split Atomic KMS & High-FD `OUTFD >= 10` pipe compatibility, introduced in `V26.11-RC2-PRE2`) alongside Pixel 7 Pro / OrangeFox R12.0.

### Removed
- **Legacy 2013 Windows Build Tooling:**
  - Removed obsolete root batch scripts (`clean.bat`, `deploy.bat`, `make.bat`, `makeall.bat`, `push.bat`) and the `tools/` directory (`7z.*`, `AStyle.exe`, `beauty.bat`, `android_building.sh`), which were unused by GitHub Actions / `build.py` and incompatible with the modern multi-arch `update-binary` dispatcher.
  - Removed the dead legacy `aroma_installer.zip` target from `Android.mk`.

---

## [V26.11-RC2-PRE2] — 2026-11-20 *(Pre-Release)*

Focus: Qualcomm `msm_drm` / Dual-LM Source-Split support (AERA Recovery on OnePlus 15), high-FD pipe compatibility, and CI/repo polish.

### Fixed
- **Qualcomm `msm_drm` & Dual-LM Source-Split Atomic KMS (`src/libs/graph_drm.c`):**
  - Prioritizes the plane already active on the target CRTC (`Pass 1`) instead of picking an idle/incompatible SSPP plane (`-EINVAL`).
  - Validates and switches dumb-buffer pixel formats against `DRM_IOCTL_MODE_GETPLANE` supported formats.
  - Adopts `saved_crtc.mode` when valid and adds progressive non-modeset / `FB_ID`-only atomic commit fallbacks (`amode=0..3`) for strict drivers.
  - Saves and restores the primary plane's original `SRC_X/Y/W/H`, `CRTC_X/Y/W/H`, `CRTC_ID`, and `FB_ID` alongside overlay planes in `ag_drm_free_ctx()` before `RMFB` and `SIGCONT` — preventing `_sde_crtc_validate_src_split_order` `-EINVAL` failures and UI freezes when returning to AERA Recovery (OnePlus 15).
  - Retries full plane+overlay restore (without and with `ALLOW_MODESET`) before falling back to `FB_ID`-only restore.
- **High File Descriptor (`OUTFD >= 10`) & Shell Fallbacks:**
  - `assets/META-INF/com/google/android/update-binary`: Replaced `>&"$OUTFD"` with `> "/proc/self/fd/$OUTFD"` (fixes `mksh`/Toybox `illegal file descriptor name` when recovery passes e.g. `OUTFD=26`) and fixed fallback extraction under Toybox/BusyBox `unzip`.
  - `magisk-template/META-INF/com/google/android/magisk-installer`: Updated `ui_print()` to use `> "/proc/self/fd/$OUTFD"` as well.

### Changed & Added
- **CI Release Rules (`.github/workflows/build.yml`):** Tag pushes containing `-PRE` or `-TEST` are automatically marked as `prerelease` without overwriting `latest`.
- **Docs & Repo:** Added compressed screenshots for `README.md` / `XDA_THREAD.txt` and added `.github/FUNDING.yml`.

---

## [V26.11-RC1] — 2026-11-19

Initial **AROMA-Next-Installer** release vs. `amarullz/AROMA-Installer` (`de82ccc`), verified on Google Pixel 7 Pro + OrangeFox R12.0.

### Added
- **Pure-ioctl Linux DRM/KMS & Atomic KMS Backend (`src/libs/graph_drm.c`):**
  - Detects and reuses inherited DRM master FDs via `/proc/self/fd` when `/dev/dri/card0` is inherited without `O_CLOEXEC`.
  - Implements Atomic KMS (`DRM_IOCTL_MODE_ATOMIC`) with double-buffered dumb buffers, disables/restores active recovery overlay planes, and restores saved scanout FBs before `RMFB`.
  - Queries `DRM_IOCTL_VERSION` (`exynos` / `dpu`) for native `RGBA8888` byte-order shifts on Exynos/Tensor panels and standard `XRGB8888`/`ABGR8888` shifts elsewhere, with legacy `SETCRTC` + `DIRTYFB` fallback.
- **Display Backend Selection & Safe Exit (`src/libs/aroma_graph.c`, `src/main/aroma.c`, `src/aroma.h`):**
  - Added `ag_backend()` (`0 = none`, `1 = fbdev`, `2 = drm`) and `AROMA_DISPLAY=drm|fbdev` override.
  - Added `AROMA_EXIT_NO_DISPLAY` (`77`) so AROMA-Next resumes parent recovery and triggers the non-GUI fallback instead of hanging when no display backend is available.
  - Walks ancestor PIDs up to `recovery`/`twrp` to `SIGSTOP` / `SIGCONT` both shell dispatchers and the recovery compositor cleanly in reverse order.
- **Universal Multi-Arch Dispatcher (`assets/META-INF/com/google/android/update-binary`):**
  - Detects `BOOTMODE` (`true` in Magisk/KernelSU/APatch app vs. `false` in recovery), picks `arm64` / `arm32` / `x86_64` at runtime, and falls back to `magisk-installer` / `update-binary-installer` when `BOOTMODE=true` or exit code is `77`.
- **Magisk / KernelSU / APatch Module Template (`magisk-template/`):**
  - Added `aroma-mod-lib.sh` (`aroma_mod_init`, `aroma_probe_rw`, `aroma_mod_copy`, `aroma_mod_delete`, `aroma_mod_edit_prop`, `aroma_mod_patch_file`) defaulting to safe **Systemless Overlay Mode** with optional **Direct RW Mode** for pre-converted `RO2RW`/`SystemRW` partitions.
  - Added `aroma-env-check.sh` (probes root managers & partition writability at startup), `aroma-config`, `customize.sh`, `module.prop`, `files/custom_config.example`, and `magisk-installer` (with standalone `/data/adb/modules` recovery fallback).
- **UI, Themes & Screenshot Feedback (`src/controls/aroma_controls.c`, `src/main/aroma_ui.c`, `src/main/aroma_installer.c`):**
  - Added `blacknwhite` as the default theme and **Select Theme** in the 3-Dot Menu with live page theme reloading (`blacknwhite`, `ics`, `miui4`, `miui`, `touchwiz`, `franzyroy`, `generic`).
  - Added `aui_ensure_ready()` so `alert()`, `confirm()`, and `textdialog()` initialize theme/fonts even before the first `viewbox()`.
  - Added `aw_draw_dialog_border()`, `ag_getcolorset()` contrast fallbacks, `blacknwhite` 9-patch progress bar + monochrome button icons, bounded install glow animation, and camera-shutter flash feedback in `ag_takescreenshoot()`.
- **Build Tooling, Versioning & CI:**
  - Dynamic `%y.%m` (`26.11`) `AROMA_VERSION` and `%d.%H` `AROMA_BUILD` (`src/aroma.h`, `Android.mk`, `build.py`).
  - Added `Application.mk` (`arm64-v8a`, `armeabi-v7a`, `android-35`), `build.py` (Zig cross-compile + ZIP packager), `.github/workflows/build.yml` (NDK r27c + automated GitHub Releases), `README.md`, `XDA_THREAD.txt`, `.gitignore`, and `.gitattributes`.

### Changed & Fixed
- **64-bit (`arm64-v8a`) & C11 Compatibility:**
  - `src/libs/aroma_memory.c`: Replaced 32-bit pointer tracking with `uintptr_t` / `%llx` / `strtoull`.
  - `src/libs/aroma_graph.c`: Fixed `int` ↔ `void *` casts via `intptr_t`; clamped `ag_dp >= 1`.
  - `src/libs/neon/blt_neon.c`: Fixed uninitialized loop index `i` in `aBlt32_neon` fallback and enabled NEON intrinsics on `arm64-v8a`.
  - `libs/minzip/Zip.c` & `libs/minzip/inline_magic.h`: Fixed pointer casts via `intptr_t` and switched `INLINE` to `static __inline__`.
  - `Android.mk`: Removed legacy `libm`/`libc` static lib deps (using `-lm` + `-static`), removed `LOCAL_MODULE_PATH`, excluded 32-bit `.s` assembly on `arm64-v8a`, enabled NEON on `armeabi-v7a`.
- **Framebuffer (`fbdev`) Fixes (`src/libs/aroma_graph.c`):**
  - Added `/dev/fb0` fallback, `MAP_FAILED` check, `ag_fb = -1` init, and reading actual `FBIOGET_VSCREENINFO` channel bit offsets.
- **Touch, Key & Haptic Fixes (`src/libs/input/input_driver.c`, `translate_touch.c`, `src/libs/aroma_input.c`):**
  - Raised `INDR_MAXDEV` (`15` → `64`) and `dev->file` buffer (`10` → `64`).
  - Added Type-B multitouch (`ABS_MT_SLOT`) filtering, per-device release state, `BTN_TOUCH` up handling, unsigned `(1U << 31)` shift, `ABS_X`/`ABS_Y` calibration fallback, and non-touch `EV_KEY` passthrough on combo devices.
  - Deferred `KEY_VOLUMEDOWN` / `KEY_POWER` until release with mutual combo suppression so `Vol-Down + Power` screenshots don't trigger accidental UI actions.
  - Added `/sys/class/leds/vibrator/{duration,activate}` haptic fallback in `vibrate()`.
- **Core Bugfixes:**
  - `src/libs/aroma_array.c`: Fixed `sizeof(AARRAY)` → `sizeof(AARRAY_ITEM)` allocation and `NULL` key guards after `aarray_del()`.
  - `src/libs/aroma_zip.c`: Fixed `mkdir(AROMA_TMP, 755)` → `0755`.
  - `src/libs/aroma_libs.c`: Fixed `abs()` → `fabs()` on float `p->velocity`.
  - `src/main/aroma_installer.c`: Added `magisk-installer` extraction fallback, `chmod(..., 0755)`, and `NULL` guards for `.install.log`.
  - `src/main/aroma_ui.c`: Replaced hardcoded `/sbin/mount` and `/sbin/umount` with dynamic path lookup.
