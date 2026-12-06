/*
 * Copyright (C) 2026 Miustone (AROMA-Next-Installer)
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
 * Unified Automatic Installation Logging for AROMA-Next-Installer (ANI)
 *
 * Automatically writes complete session + install logs to:
 *   /sdcard/ANI/<ProjectName>/<ProjectName>_YYYYMMDD_HHMMSS.log
 * with transparent fallbacks (/data/media/0/ANI, /storage/emulated/0/ANI,
 * /cache/ANI, /tmp/ANI) when Recovery /sdcard is unmounted or encrypted.
 *
 * Works across all execution modes:
 *   - BOOTMODE=0 Recovery Touch GUI (DRM/fbdev)
 *   - BOOTMODE=0 Recovery Volume Key Fallback (EXIT 77)
 *   - BOOTMODE=1 Android Root App (Magisk / KernelSU / APatch) handoff
 */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/vfs.h>
#include <time.h>
#include <unistd.h>
#include "../aroma.h"

static char g_ani_last_log_path[512] = {0};
static int  g_ani_last_exit_code     = 0;
static byte g_ani_has_exit_code      = 0;

byte ani_dir_is_mounted(const char * dir) {
  struct stat st;
  struct statfs dfs;
  if (!dir || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
    return 0;
  }
  if (statfs(dir, &dfs) == 0) {
    unsigned long ft = (unsigned long) dfs.f_type;
    if (ft == 0x858458f6UL || ft == 0x01021994UL) { /* ramfs / tmpfs */
      return 0;
    }
  }
  return 1;
}

static int ani_mkdir_p(const char * dir) {
  if (!dir || !dir[0]) return 0;
  char tmp[512];
  snprintf(tmp, sizeof(tmp), "%s", dir);
  size_t len = strlen(tmp);
  while (len > 1 && tmp[len - 1] == '/') {
    tmp[--len] = '\0';
  }
  char * p;
  for (p = tmp + 1; *p; p++) {
    if (*p == '/') {
      *p = '\0';
      if (mkdir(tmp, 0775) != 0 && errno != EEXIST) {
        return 0;
      }
      *p = '/';
    }
  }
  if (mkdir(tmp, 0775) != 0 && errno != EEXIST) {
    return 0;
  }
  return 1;
}

static void ani_strip_markup_plain(const char * src, char * dst, size_t dst_sz) {
  if (!dst || dst_sz == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t w = 0;
  const char * p = src;
  while (*p && w + 1 < dst_sz) {
    if (*p == '<') {
      const char * end = strchr(p, '>');
      if (end && (size_t)(end - p) < 24) {
        char c1 = p[1];
        if (c1 == '#' || c1 == '/' || c1 == '@' || c1 == '*' ||
            ((c1 == 'b' || c1 == 'i' || c1 == 'u') && p[2] == '>')) {
          p = end + 1;
          continue;
        }
      }
    }
    dst[w++] = *p++;
  }
  dst[w] = '\0';
}

void ani_log_sanitize_project(const char * raw, char * out, size_t out_sz) {
  if (!out || out_sz == 0) return;
  if (!raw || !raw[0]) {
    snprintf(out, out_sz, "AROMA-Next");
    return;
  }

  char plain[256];
  ani_strip_markup_plain(raw, plain, sizeof(plain));

  size_t max_len = (out_sz - 1 < 64) ? (out_sz - 1) : 64;
  size_t w = 0;
  byte prev_sep = 1;
  const char * p = plain;
  while (*p && w < max_len) {
    unsigned char ch = (unsigned char) *p++;
    if (isalnum(ch)) {
      out[w++] = (char) ch;
      prev_sep = 0;
    }
    else if (ch == '-' || ch == '_' || ch == '.') {
      if (!prev_sep) {
        out[w++] = (char) ch;
        prev_sep = 1;
      }
    }
    else {
      if (!prev_sep) {
        out[w++] = '_';
        prev_sep = 1;
      }
    }
  }
  while (w > 0 && (out[w - 1] == '_' || out[w - 1] == '-' || out[w - 1] == '.')) {
    w--;
  }
  out[w] = '\0';

  if (out[0] == '\0') {
    snprintf(out, out_sz, "AROMA-Next");
  }
}

static int ani_is_generic_rom_name(const char * s) {
  if (!s || !s[0]) return 1;
  if (strcmp(s, "AROMA Installer") == 0) return 1;
  if (strcmp(s, "AROMA-Next") == 0) return 1;
  if (strcmp(s, "AROMA-Next-Installer") == 0) return 1;
  if (strcmp(s, "Sample ROM") == 0) return 1;
  return 0;
}

void ani_log_project_name(char * out, size_t out_sz) {
  const char * env_proj = getenv("ANI_PROJECT_NAME");
  if (env_proj && env_proj[0]) {
    ani_log_sanitize_project(env_proj, out, out_sz);
    return;
  }

  const char * rom_name = acfg()->rom_name;
  if (!ani_is_generic_rom_name(rom_name)) {
    ani_log_sanitize_project(rom_name, out, out_sz);
    return;
  }

  /* Fallback to ZIP filename basename without .zip extension */
  const char * zip = getArgv(1);
  if (zip && zip[0]) {
    const char * base = strrchr(zip, '/');
    base = base ? (base + 1) : zip;
    char zbuf[256];
    snprintf(zbuf, sizeof(zbuf), "%s", base);
    size_t blen = strlen(zbuf);
    if (blen > 4 && strcasecmp(zbuf + blen - 4, ".zip") == 0) {
      zbuf[blen - 4] = '\0';
    }
    if (zbuf[0]) {
      ani_log_sanitize_project(zbuf, out, out_sz);
      return;
    }
  }

  snprintf(out, out_sz, "AROMA-Next");
}

static void ani_format_time(char * readable, size_t rsz, char * compact, size_t csz) {
  time_t now = time(NULL);
  struct tm tm_buf;
  struct tm * t = NULL;
  if (ag_android_has_tz()) {
    time_t adj = now + ((time_t) ag_android_tz_offset_min() * 60);
    t = gmtime_r(&adj, &tm_buf);
  }
  else {
    t = localtime_r(&now, &tm_buf);
  }
  if (t) {
    if (readable && rsz > 0) {
      strftime(readable, rsz, "%Y-%m-%d %H:%M:%S", t);
    }
    if (compact && csz > 0) {
      strftime(compact, csz, "%Y%m%d_%H%M%S", t);
    }
  }
  else {
    if (readable && rsz > 0) snprintf(readable, rsz, "unknown");
    if (compact && csz > 0) snprintf(compact, csz, "00000000_000000");
  }
}

void ani_log_append_session(const char * tag, const char * text) {
  char path[320];
  snprintf(path, sizeof(path), "%s/.session.log", AROMA_TMP);
  FILE * fp = fopen(path, "ab");
  if (!fp) return;
  char ts[32];
  ani_format_time(ts, sizeof(ts), NULL, 0);
  fprintf(fp, "[%s] [%s] %s\n", ts, tag ? tag : "INFO", text ? text : "");
  fclose(fp);
}

void ani_log_append_volkey(const char * line) {
  char path[320];
  snprintf(path, sizeof(path), "%s/.volkey.log", AROMA_TMP);
  FILE * fp = fopen(path, "ab");
  if (!fp) return;
  fprintf(fp, "%s\n", line ? line : "");
  fclose(fp);
}

static void ani_read_sysprop(const char * prop, char * out, size_t out_sz) {
  out[0] = '\0';
  char cmd[192];
  snprintf(cmd, sizeof(cmd), "getprop %s 2>/dev/null", prop);
  FILE * fp = popen(cmd, "r");
  if (!fp) return;
  if (fgets(out, (int) out_sz, fp) != NULL) {
    size_t len = strlen(out);
    while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r')) {
      out[--len] = '\0';
    }
  }
  pclose(fp);
}

static void ani_detect_root_manager(char * out, size_t out_sz) {
  const char * ksu = getenv("KSU");
  const char * ap  = getenv("APATCH");
  if (ksu && strcmp(ksu, "true") == 0) {
    snprintf(out, out_sz, "KernelSU");
    return;
  }
  if (ap && strcmp(ap, "true") == 0) {
    snprintf(out, out_sz, "APatch");
    return;
  }
  if (access("/data/adb/ksu", F_OK) == 0 || access("/data/adb/ksud", F_OK) == 0) {
    snprintf(out, out_sz, "KernelSU");
    return;
  }
  if (access("/data/adb/ap", F_OK) == 0 || access("/data/adb/apd", F_OK) == 0) {
    snprintf(out, out_sz, "APatch");
    return;
  }
  if (access("/data/adb/magisk", F_OK) == 0) {
    snprintf(out, out_sz, "Magisk");
    return;
  }
  snprintf(out, out_sz, "Unknown / Recovery");
}

static void ani_append_file_contents(FILE * dst, const char * src_path) {
  FILE * src = fopen(src_path, "rb");
  if (!src) return;
  char buf[4096];
  size_t n;
  byte ended_nl = 1;
  while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
    fwrite(buf, 1, n, dst);
    ended_nl = (buf[n - 1] == '\n') ? 1 : 0;
  }
  if (!ended_nl) {
    fputc('\n', dst);
  }
  fclose(src);
}

static int ani_cmp_strptr(const void * a, const void * b) {
  const char * sa = *(const char * const *) a;
  const char * sb = *(const char * const *) b;
  return strcmp(sa, sb);
}

static void ani_dump_tmp_props(FILE * dst) {
  DIR * dir = opendir(AROMA_TMP);
  if (!dir) {
    fprintf(dst, "(none)\n");
    return;
  }
  char * names[128];
  int cnt = 0;
  struct dirent * de;
  while ((de = readdir(dir)) != NULL && cnt < 128) {
    if (de->d_name[0] == '.') continue;
    size_t len = strlen(de->d_name);
    if (len > 5 && strcmp(de->d_name + len - 5, ".prop") == 0) {
      names[cnt++] = strdup(de->d_name);
    }
  }
  closedir(dir);

  if (cnt == 0) {
    fprintf(dst, "(no .prop selection files generated)\n");
    return;
  }

  qsort(names, (size_t) cnt, sizeof(char *), ani_cmp_strptr);
  int i;
  for (i = 0; i < cnt; i++) {
    char ppath[384];
    snprintf(ppath, sizeof(ppath), "%s/%s", AROMA_TMP, names[i]);
    fprintf(dst, "--- %s ---\n", names[i]);
    ani_append_file_contents(dst, ppath);
    free(names[i]);
  }
}

static FILE * ani_open_log_target(const char * project, const char * compact_ts, char * out_path, size_t out_sz) {
  /* Reuse the already-created session log path on refresh/re-save */
  if (g_ani_last_log_path[0] != '\0') {
    FILE * fp = fopen(g_ani_last_log_path, "wb");
    if (fp) {
      snprintf(out_path, out_sz, "%s", g_ani_last_log_path);
      return fp;
    }
  }

  const char * roots[] = {
    "/sdcard/ANI",
    "/data/media/0/ANI",
    "/storage/emulated/0/ANI",
    "/cache/ANI",
    "/tmp/ANI",
    NULL
  };

  int i;
  for (i = 0; roots[i] != NULL; i++) {
    char dir[400];
    snprintf(dir, sizeof(dir), "%s/%s", roots[i], project);
    /* Skip unmounted rootfs stubs (/sdcard, /cache, etc.) on AOSP recovery ramdisks */
    if (i == 0 && !ani_dir_is_mounted("/sdcard")) continue;
    if (i == 1 && !ani_dir_is_mounted("/data/media/0")) continue;
    if (i == 2 && !ani_dir_is_mounted("/storage/emulated/0")) continue;
    if (i == 3 && (!ani_dir_is_mounted("/cache") || access("/cache", W_OK) != 0)) continue;

    if (!ani_mkdir_p(dir)) continue;

    char full[512];
    snprintf(full, sizeof(full), "%s/%s_%s.log", dir, project, compact_ts);
    FILE * fp = fopen(full, "wb");
    if (fp) {
      snprintf(out_path, out_sz, "%s", full);
      return fp;
    }
  }

  /* Last-resort fallback: next to ZIP package */
  const char * zip = getArgv(1);
  if (zip && zip[0]) {
    char full[512];
    snprintf(full, sizeof(full), "%s.log.txt", zip);
    FILE * fp = fopen(full, "wb");
    if (fp) {
      snprintf(out_path, out_sz, "%s", full);
      return fp;
    }
  }
  return NULL;
}

byte ani_log_auto_save(int exit_code, byte config_only) {
  if (!config_only) {
    g_ani_last_exit_code = exit_code;
    g_ani_has_exit_code  = 1;
  }
  char project[96];
  ani_log_project_name(project, sizeof(project));

  char ts_human[32], ts_compact[32];
  ani_format_time(ts_human, sizeof(ts_human), ts_compact, sizeof(ts_compact));

  char target_path[512];
  FILE * fp = ani_open_log_target(project, ts_compact, target_path, sizeof(target_path));
  if (!fp) {
    return 0;
  }

  const char * mode_str = "BOOTMODE=0 (Recovery Touch GUI)";
  if (a_volkey_mode()) {
    mode_str = config_only
      ? "BOOTMODE=1 (Android App — Native Volume Key Selector)"
      : "BOOTMODE=0 (Recovery — Volume Key Fallback)";
  }
  else if (ag_backend() == 3 || config_only) {
    mode_str = "BOOTMODE=1 (Android App — Native Touch GUI + AudioTrack)";
  }

  char model[128], device[128], brand[128], rel[64], sdk[32], slot[32], rootmgr[64];
  ani_read_sysprop("ro.product.model", model, sizeof(model));
  ani_read_sysprop("ro.product.device", device, sizeof(device));
  ani_read_sysprop("ro.product.brand", brand, sizeof(brand));
  ani_read_sysprop("ro.build.version.release", rel, sizeof(rel));
  ani_read_sysprop("ro.build.version.sdk", sdk, sizeof(sdk));
  aui_get_slot_suffix(slot, sizeof(slot));
  ani_detect_root_manager(rootmgr, sizeof(rootmgr));

  struct utsname uts;
  const char * arch = (uname(&uts) == 0) ? uts.machine : "unknown";

  fprintf(fp,
    "====================================================================\n"
    "  AROMA-Next-Installer (ANI) — Automatic Installation Log\n"
    "====================================================================\n"
    "Timestamp     : %s\n"
    "ANI Engine    : %s %s (Build %s %s)\n"
    "Mode          : %s\n"
    "Project       : %s%s%s\n"
    "Version       : %s\n"
    "Author        : %s\n"
    "Target Device : %s\n"
    "ZIP Package   : %s\n",
    ts_human,
    AROMA_NAME, AROMA_VERSION, AROMA_BUILD, AROMA_BUILD_CN,
    mode_str,
    project,
    (acfg()->rom_name[0] && strcmp(acfg()->rom_name, project) != 0) ? " / " : "",
    (acfg()->rom_name[0] && strcmp(acfg()->rom_name, project) != 0) ? acfg()->rom_name : "",
    acfg()->rom_version[0] ? acfg()->rom_version : "(unspecified)",
    acfg()->rom_author[0] ? acfg()->rom_author : "(unspecified)",
    acfg()->rom_device[0] ? acfg()->rom_device : "(unspecified)",
    getArgv(1) ? getArgv(1) : "(unknown)"
  );

  if (config_only) {
    fprintf(fp, "Exit Status   : CONFIG_CAPTURED (handing off to customize.sh)\n");
  }
  else {
    fprintf(fp, "Exit Status   : %d (%s)\n", exit_code, (exit_code == 0) ? "SUCCESS" : "ERROR");
  }

  fprintf(fp,
    "--------------------------------------------------------------------\n"
    "[Device & Environment]\n"
    "Model         : %s (%s)\n"
    "Brand         : %s\n"
    "Android / SDK : Android %s (API %s)\n"
    "Architecture  : %s\n"
    "Active Slot   : %s\n"
    "Root Manager  : %s\n"
    "AROMA_TMP     : %s\n"
    "--------------------------------------------------------------------\n"
    "[ANI User Selections (*.prop)]\n",
    model[0] ? model : "unknown",
    device[0] ? device : "unknown",
    brand[0] ? brand : "unknown",
    rel[0] ? rel : "unknown",
    sdk[0] ? sdk : "unknown",
    arch,
    slot[0] ? slot : "non-A/B",
    rootmgr,
    AROMA_TMP
  );
  ani_dump_tmp_props(fp);

  char session_path[320];
  snprintf(session_path, sizeof(session_path), "%s/.session.log", AROMA_TMP);
  if (file_exists(session_path)) {
    fprintf(fp,
      "--------------------------------------------------------------------\n"
      "[Pre-Install Probes & Exec Commands]\n");
    ani_append_file_contents(fp, session_path);
  }

  char vk_path[320];
  snprintf(vk_path, sizeof(vk_path), "%s/.volkey.log", AROMA_TMP);
  if (file_exists(vk_path)) {
    fprintf(fp,
      "--------------------------------------------------------------------\n"
      "[Volume Key Wizard Transcript]\n");
    ani_append_file_contents(fp, vk_path);
  }

  if (config_only) {
    fprintf(fp,
      "--------------------------------------------------------------------\n"
      "[Module Installation Output (BOOTMODE=1)]\n");
  }
  else {
    fprintf(fp,
      "--------------------------------------------------------------------\n"
      "[Installation Output]\n");
    if (file_exists(AROMA_INSTALL_LOG)) {
      ani_append_file_contents(fp, AROMA_INSTALL_LOG);
    }
    else {
      fprintf(fp, "(no installation output recorded)\n");
    }
    fprintf(fp,
      "====================================================================\n"
      "  End of ANI Installation Log (%s)\n"
      "====================================================================\n",
      ts_human);
  }

  fclose(fp);
  chmod(target_path, 0644);
  snprintf(g_ani_last_log_path, sizeof(g_ani_last_log_path), "%s", target_path);

  /* Export exact saved path to $AROMA_TMP/ani_log_file for shell handoff (BOOTMODE=1) */
  char marker[320];
  snprintf(marker, sizeof(marker), "%s/ani_log_file", AROMA_TMP);
  FILE * mfp = fopen(marker, "wb");
  if (mfp) {
    fprintf(mfp, "%s\n", target_path);
    fclose(mfp);
    chmod(marker, 0644);
  }
  return 1;
}

const char * ani_log_last_path(void) {
  return g_ani_last_log_path;
}

byte ani_log_has_install_log(void) {
  if (g_ani_last_log_path[0] != '\0') return 1;
  return file_exists(AROMA_INSTALL_LOG) ? 1 : 0;
}

void ani_log_show_save_dialog(AWINDOWP parent) {
  byte ok = ani_log_auto_save(g_ani_has_exit_code ? g_ani_last_exit_code : 0, 0);
  if (ok && g_ani_last_log_path[0] != '\0') {
    char msg[768];
    snprintf(msg, sizeof(msg),
      "Install Log has been saved to:\n\n<#060>%s</#>\n\n"
      "Share this file if you need troubleshooting support.",
      g_ani_last_log_path);
    aw_alert(
      parent,
      "Install Log Saved",
      msg,
      "@info",
      NULL
    );
  }
  else {
    aw_alert(
      parent,
      "Save Install Log Error",
      "Cannot save the install log.\n\n"
      "Make sure internal storage (/sdcard) is decrypted and mounted in Recovery.",
      "@alert",
      NULL
    );
  }
}
