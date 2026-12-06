/*
 * Copyright (C) 2026 AROMA-Next-Installer Contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Booted Android (BOOTMODE=1: Magisk / KernelSU / APatch) display + audio bridge.
 *
 * Spawns our embedded 6 KB pure-public-API DEX (com.aroma.next.AniBridge) via
 * /system/bin/app_process{64,} to present a fullscreen top-layer SurfaceControl
 * over SurfaceFlinger (Android 10-17+ / API 29-37+) and play decoded UI sounds
 * through Android's AudioTrack (internal stereo speakers / active audio route).
 *
 * If Android SurfaceFlinger or app_process is unavailable (e.g. Recovery,
 * Android <10, screen off, or headless ADB), ag_android_init() returns 0 cleanly
 * so AROMA-Next falls back automatically to fbdev/DRM or Volume-Key mode.
 */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "ani_bridge_dex.h"

static pthread_mutex_t g_and_lock = PTHREAD_MUTEX_INITIALIZER;
static pid_t           g_and_pid  = -1;
static int             g_and_to   = -1; /* C -> Java stdin */
static int             g_and_from = -1; /* Java stdout -> C */
static int             g_and_fbfd = -1;
static unsigned char * g_and_map  = NULL;
static size_t          g_and_map_sz = 0;
static int             g_and_w    = 0;
static int             g_and_h    = 0;
static int             g_and_fps  = 60;
static int             g_and_tz_min = 0;
static unsigned char   g_and_has_tz = 0;
static volatile unsigned char g_and_alive = 0;
static long long       g_and_last_wake_ms = 0;
static char            g_and_jar_path[256] = {0};
static char            g_and_fb_path[256]  = {0};

static long long ag_and_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ((long long) ts.tv_sec * 1000LL) + ((long long) ts.tv_nsec / 1000000LL);
}

static int ag_and_write_all(int fd, const void * buf, size_t len) {
  const unsigned char * p = (const unsigned char *) buf;
  size_t off = 0;
  while (off < len) {
    ssize_t w = write(fd, p + off, len - off);
    if (w < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (w == 0) return -1;
    off += (size_t) w;
  }
  return 0;
}

static void ag_and_load_init_environ(void) {
  /* Restore BOOTCLASSPATH / ANDROID_* if root manager stripped env (e.g. ksud/apd) */
  if (getenv("BOOTCLASSPATH") && getenv("ANDROID_ROOT") && getenv("ANDROID_DATA")) {
    return;
  }
  FILE * fp = fopen("/init.environ.rc", "r");
  if (!fp) {
    setenv("ANDROID_ROOT", "/system", 0);
    setenv("ANDROID_DATA", "/data", 0);
    return;
  }
  char line[4096];
  while (fgets(line, sizeof(line), fp)) {
    char * p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "export ", 7) != 0) continue;
    p += 7;
    while (*p == ' ' || *p == '\t') p++;
    char * key = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
    if (!*p) continue;
    *p++ = '\0';
    while (*p == ' ' || *p == '\t') p++;
    char * val = p;
    size_t vlen = strlen(val);
    while (vlen > 0 && (val[vlen - 1] == '\r' || val[vlen - 1] == '\n' ||
                        val[vlen - 1] == ' '  || val[vlen - 1] == '\t')) {
      val[--vlen] = '\0';
    }
    if (key[0] && val[0]) {
      setenv(key, val, 0);
    }
  }
  fclose(fp);
  setenv("ANDROID_ROOT", "/system", 0);
  setenv("ANDROID_DATA", "/data", 0);
}

static const char * ag_and_pick_app_process(void) {
#if defined(__LP64__) || defined(__aarch64__) || defined(__x86_64__)
  if (access("/system/bin/app_process64", X_OK) == 0) return "/system/bin/app_process64";
#else
  if (access("/system/bin/app_process32", X_OK) == 0) return "/system/bin/app_process32";
#endif
  if (access("/system/bin/app_process", X_OK) == 0) return "/system/bin/app_process";
  if (access("/system/bin/app_process64", X_OK) == 0) return "/system/bin/app_process64";
  return NULL;
}

static int ag_and_pick_workdir(char * out_dir, size_t out_sz) {
  static const char * dirs[] = { "/dev/tmp", "/data/local/tmp", "/tmp" };
  size_t i;
  for (i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
    if (access(dirs[i], W_OK) == 0 || mkdir(dirs[i], 0755) == 0) {
      snprintf(out_dir, out_sz, "%s", dirs[i]);
      return 1;
    }
  }
  return 0;
}

static void ag_and_cleanup_unlocked(void) {
  g_and_alive = 0;

  if (g_and_to >= 0) {
    unsigned char q = 'Q';
    (void) write(g_and_to, &q, 1);
    close(g_and_to);
    g_and_to = -1;
  }
  if (g_and_from >= 0) {
    close(g_and_from);
    g_and_from = -1;
  }
  if (g_and_pid > 0) {
    int status = 0;
    int waited = 0;
    int i;
    for (i = 0; i < 25; i++) {
      pid_t r = waitpid(g_and_pid, &status, WNOHANG);
      if (r == g_and_pid || r < 0) {
        waited = 1;
        break;
      }
      usleep(20000);
    }
    if (!waited) {
      kill(g_and_pid, SIGKILL);
      (void) waitpid(g_and_pid, &status, 0);
    }
    g_and_pid = -1;
  }
  if (g_and_map != NULL && g_and_map != MAP_FAILED) {
    munmap(g_and_map, g_and_map_sz);
  }
  g_and_map = NULL;
  g_and_map_sz = 0;
  if (g_and_fbfd >= 0) {
    close(g_and_fbfd);
    g_and_fbfd = -1;
  }
  if (g_and_fb_path[0]) {
    unlink(g_and_fb_path);
    g_and_fb_path[0] = '\0';
  }
  if (g_and_jar_path[0]) {
    chmod(g_and_jar_path, 0600);
    unlink(g_and_jar_path);
    g_and_jar_path[0] = '\0';
  }
  g_and_w = 0;
  g_and_h = 0;
  g_and_fps = 60;
}

unsigned char ag_android_is_booted_env(void) {
  if (getenv("AROMA_NO_ANDROID_GUI") && strcmp(getenv("AROMA_NO_ANDROID_GUI"), "1") == 0) {
    return 0;
  }
  if (access("/system/framework/framework.jar", R_OK) != 0) {
    return 0;
  }
  if (!ag_and_pick_app_process()) {
    return 0;
  }
  return 1;
}

unsigned char ag_android_is_active(void) {
  return g_and_alive;
}

int ag_android_vrefresh(void) {
  return (g_and_fps >= 30 && g_and_fps <= 240) ? g_and_fps : 60;
}

unsigned char ag_android_has_tz(void) {
  return g_and_has_tz;
}

int ag_android_tz_offset_min(void) {
  return g_and_tz_min;
}

/* Async-signal-safe emergency teardown: closing stdin pipe causes AniBridge to tear down SurfaceControl immediately */
void ag_android_emergency_close(void) {
  if (g_and_to >= 0) {
    close(g_and_to);
    g_and_to = -1;
  }
  g_and_alive = 0;
}

unsigned char ag_android_init(int * out_w, int * out_h, int * out_pitch,
                              unsigned char ** out_map, unsigned char * out_shifts) {
  if (!ag_android_is_booted_env()) {
    return 0;
  }

  const char * app_proc = ag_and_pick_app_process();
  if (!app_proc) {
    return 0;
  }

  pthread_mutex_lock(&g_and_lock);
  if (g_and_alive) {
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }

  char workdir[128];
  if (!ag_and_pick_workdir(workdir, sizeof(workdir))) {
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }

  pid_t me = getpid();
  snprintf(g_and_jar_path, sizeof(g_and_jar_path), "%s/ani_bridge_%d.jar", workdir, (int) me);
  snprintf(g_and_fb_path,  sizeof(g_and_fb_path),  "%s/ani_fb_%d.raw",     workdir, (int) me);

  /* Extract embedded 6 KB DEX JAR read-only (0444 satisfies Android 14+ safer DCL) */
  unlink(g_and_jar_path);
  int jfd = open(g_and_jar_path, O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0644);
  if (jfd < 0) {
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }
  if (ag_and_write_all(jfd, ani_bridge_jar_data, (size_t) ani_bridge_jar_len) != 0) {
    close(jfd);
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }
  close(jfd);
  chmod(g_and_jar_path, 0444);

  int p_in[2]  = { -1, -1 }; /* parent write -> child stdin */
  int p_out[2] = { -1, -1 }; /* child stdout -> parent read */
  if (pipe(p_in) != 0 || pipe(p_out) != 0) {
    if (p_in[0] >= 0) { close(p_in[0]); close(p_in[1]); }
    if (p_out[0] >= 0) { close(p_out[0]); close(p_out[1]); }
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }

  pid_t pid = fork();
  if (pid < 0) {
    close(p_in[0]); close(p_in[1]);
    close(p_out[0]); close(p_out[1]);
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }

  if (pid == 0) {
    /* Child: launch app_process com.aroma.next.AniBridge <fb_path> */
    dup2(p_in[0], STDIN_FILENO);
    dup2(p_out[1], STDOUT_FILENO);
    int devnull = open("/dev/null", O_WRONLY);
    if (devnull >= 0) {
      /* Keep stderr out of Magisk/KSU UI log unless AROMA_ANDROID_DEBUG=1 */
      if (!getenv("AROMA_ANDROID_DEBUG")) {
        dup2(devnull, STDERR_FILENO);
      }
      close(devnull);
    }
    close(p_in[0]); close(p_in[1]);
    close(p_out[0]); close(p_out[1]);

    ag_and_load_init_environ();
    setenv("CLASSPATH", g_and_jar_path, 1);

    char * argv_exec[] = {
      (char *) app_proc,
      (char *) "/system/bin",
      (char *) "com.aroma.next.AniBridge",
      g_and_fb_path,
      NULL
    };
    execv(app_proc, argv_exec);
    _exit(127);
  }

  /* Parent */
  close(p_in[0]);
  close(p_out[1]);
  fcntl(p_in[1], F_SETFD, FD_CLOEXEC);
  fcntl(p_out[0], F_SETFD, FD_CLOEXEC);

  g_and_pid  = pid;
  g_and_to   = p_in[1];
  g_and_from = p_out[0];

  /* Wait up to 4000ms for "READY <W> <H> <FPS>\n" */
  char line[256];
  size_t lpos = 0;
  int got_line = 0;
  long long deadline = ag_and_now_ms() + 4000LL;
  while (lpos + 1 < sizeof(line)) {
    long long rem = deadline - ag_and_now_ms();
    if (rem <= 0) break;
    struct pollfd pfd;
    pfd.fd = g_and_from;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int pr = poll(&pfd, 1, (int) rem);
    if (pr <= 0) {
      if (pr < 0 && errno == EINTR) continue;
      break;
    }
    char ch = 0;
    ssize_t r = read(g_and_from, &ch, 1);
    if (r <= 0) {
      if (r < 0 && errno == EINTR) continue;
      break;
    }
    if (ch == '\n') {
      line[lpos] = '\0';
      got_line = 1;
      break;
    }
    if (ch != '\r') {
      line[lpos++] = ch;
    }
  }

  int w = 0, h = 0, fps = 60, tz_min = 0;
  int parsed = got_line ? sscanf(line, "READY %d %d %d %d", &w, &h, &fps, &tz_min) : 0;
  if (parsed < 2 || w < 240 || h < 240 || w > 4096 || h > 4096) {
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }
  if (parsed >= 4 && tz_min >= -720 && tz_min <= 840) {
    g_and_tz_min = tz_min;
    g_and_has_tz = 1;
    int abs_m = (tz_min < 0) ? -tz_min : tz_min;
    char tz_posix[32];
    /* POSIX TZ sign is inverted relative to UTC offset (UTC+1 -> "UTC-01:00") */
    snprintf(tz_posix, sizeof(tz_posix), "UTC%c%02d:%02d",
             (tz_min >= 0) ? '-' : '+', abs_m / 60, abs_m % 60);
    setenv("TZ", tz_posix, 1);
    tzset();
  }

  size_t map_sz = (size_t) w * (size_t) h * 4u;
  int fbfd = open(g_and_fb_path, O_RDWR | O_CLOEXEC);
  if (fbfd < 0) {
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }
  unsigned char * map = (unsigned char *) mmap(NULL, map_sz, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
  if (map == MAP_FAILED) {
    close(fbfd);
    ag_and_cleanup_unlocked();
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }

  g_and_fbfd   = fbfd;
  g_and_map    = map;
  g_and_map_sz = map_sz;
  g_and_w      = w;
  g_and_h      = h;
  g_and_fps    = (fps >= 30 && fps <= 240) ? fps : 60;
  g_and_alive  = 1;
  g_and_last_wake_ms = ag_and_now_ms();

  if (out_w)     *out_w     = w;
  if (out_h)     *out_h     = h;
  if (out_pitch) *out_pitch = w * 4;
  if (out_map)   *out_map   = map;
  if (out_shifts) {
    /* RGBA_8888 matches Android Bitmap.Config.ARGB_8888 copyPixelsFromBuffer */
    out_shifts[0] = 0;  /* R */
    out_shifts[1] = 8;  /* G */
    out_shifts[2] = 16; /* B */
    out_shifts[3] = 24; /* A */
  }

  pthread_mutex_unlock(&g_and_lock);
  return 1;
}

void ag_android_flush(void) {
  pthread_mutex_lock(&g_and_lock);
  if (!g_and_alive || g_and_to < 0 || g_and_from < 0) {
    pthread_mutex_unlock(&g_and_lock);
    return;
  }

  unsigned char cmd = 'F';
  if (ag_and_write_all(g_and_to, &cmd, 1) != 0) {
    g_and_alive = 0;
    pthread_mutex_unlock(&g_and_lock);
    return;
  }

  struct pollfd pfd;
  pfd.fd = g_and_from;
  pfd.events = POLLIN;
  pfd.revents = 0;
  int pr = poll(&pfd, 1, 1500);
  if (pr > 0) {
    unsigned char ack = 0;
    ssize_t r = read(g_and_from, &ack, 1);
    if (r <= 0 || ack != 'K') {
      g_and_alive = 0;
    }
  }
  else {
    g_and_alive = 0;
  }
  pthread_mutex_unlock(&g_and_lock);
}

unsigned char ag_android_play_pcm(const int16_t * pcm, unsigned int frames,
                                  unsigned int rate, unsigned int channels) {
  if (!g_and_alive || !pcm || frames == 0 || (channels != 1 && channels != 2)) {
    return 0;
  }
  size_t byte_len = (size_t) frames * (size_t) channels * 2u;
  if (byte_len == 0 || byte_len > (4u * 1024u * 1024u)) {
    return 0;
  }

  unsigned char hdr[13];
  hdr[0] = 'A';
  uint32_t r32 = (uint32_t) rate;
  uint32_t c32 = (uint32_t) channels;
  uint32_t l32 = (uint32_t) byte_len;
  hdr[1]  = (unsigned char) (r32 & 0xffu);
  hdr[2]  = (unsigned char) ((r32 >> 8) & 0xffu);
  hdr[3]  = (unsigned char) ((r32 >> 16) & 0xffu);
  hdr[4]  = (unsigned char) ((r32 >> 24) & 0xffu);
  hdr[5]  = (unsigned char) (c32 & 0xffu);
  hdr[6]  = (unsigned char) ((c32 >> 8) & 0xffu);
  hdr[7]  = (unsigned char) ((c32 >> 16) & 0xffu);
  hdr[8]  = (unsigned char) ((c32 >> 24) & 0xffu);
  hdr[9]  = (unsigned char) (l32 & 0xffu);
  hdr[10] = (unsigned char) ((l32 >> 8) & 0xffu);
  hdr[11] = (unsigned char) ((l32 >> 16) & 0xffu);
  hdr[12] = (unsigned char) ((l32 >> 24) & 0xffu);

  pthread_mutex_lock(&g_and_lock);
  if (!g_and_alive || g_and_to < 0) {
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }
  int ok = (ag_and_write_all(g_and_to, hdr, sizeof(hdr)) == 0 &&
            ag_and_write_all(g_and_to, pcm, byte_len) == 0);
  if (!ok) {
    g_and_alive = 0;
  }
  pthread_mutex_unlock(&g_and_lock);
  return ok ? 1 : 0;
}

void ag_android_keep_awake(void) {
  if (!g_and_alive) return;
  long long now = ag_and_now_ms();
  if (now - g_and_last_wake_ms < 2500LL) return;

  pthread_mutex_lock(&g_and_lock);
  if (g_and_alive && g_and_to >= 0 && (now - g_and_last_wake_ms >= 2500LL)) {
    g_and_last_wake_ms = now;
    unsigned char w = 'W';
    if (ag_and_write_all(g_and_to, &w, 1) != 0) {
      g_and_alive = 0;
    }
  }
  pthread_mutex_unlock(&g_and_lock);
}

unsigned char ag_android_set_brightness(int pct) {
  if (!g_and_alive) return 0;
  if (pct < 5) pct = 5;
  if (pct > 100) pct = 100;
  unsigned char msg[2] = { 'B', (unsigned char) pct };
  pthread_mutex_lock(&g_and_lock);
  if (!g_and_alive || g_and_to < 0) {
    pthread_mutex_unlock(&g_and_lock);
    return 0;
  }
  int ok = (ag_and_write_all(g_and_to, msg, sizeof(msg)) == 0);
  if (!ok) {
    g_and_alive = 0;
  }
  pthread_mutex_unlock(&g_and_lock);
  return ok ? 1 : 0;
}

void ag_android_close(void) {
  pthread_mutex_lock(&g_and_lock);
  ag_and_cleanup_unlocked();
  pthread_mutex_unlock(&g_and_lock);
}
