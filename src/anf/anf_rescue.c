/*
 * AROMA-Next Filemanager (ANF): Built-In Rescue Toolkit (ZIP, Bootloop-Saver, Logs, Partition Backup, Net)
 */
#include "anf_internal.h"

byte afm_is_zip_file(const char * name) {
  if (!name) return 0;
  size_t len = strlen(name);
  if (len < 4) return 0;
  const char * ext = name + (len - 4);
  return (strcasecmp(ext, ".zip") == 0) ? 1 : 0;
}

/* ZIP Inspector: lists entries & sizes inside any .zip using minzip */
void afm_inspect_zip(AWINDOWP parent, const char * zip_path) {
  ZipArchive za;
  if (mzOpenZipArchive(zip_path, &za) != 0) {
    aw_alert(parent, "ZIP Error", "Cannot open ZIP archive (corrupt or unreadable).", "@alert", NULL);
    return;
  }

  unsigned int cnt = mzZipEntryCount(&za);
  unsigned long long total_uncomp = 0;
  unsigned long long total_comp = 0;
  unsigned int i;
  for (i = 0; i < cnt; i++) {
    const ZipEntry * e = mzGetZipEntryAt(&za, i);
    if (e) {
      total_uncomp += (unsigned long long) e->uncompLen;
      total_comp   += (unsigned long long) e->compLen;
    }
  }

  size_t cap = 65536;
  char * out = (char *) malloc(cap);
  if (!out) {
    mzCloseZipArchive(&za);
    return;
  }
  char sz_u[32], sz_c[32];
  afm_format_size((off_t) total_uncomp, sz_u, sizeof(sz_u));
  afm_format_size((off_t) total_comp,   sz_c, sizeof(sz_c));

  size_t pos = (size_t) snprintf(out, cap,
    "Archive: %s\nEntries: %u  |  Compressed: %s  |  Uncompressed: %s\n"
    "----------------------------------------\n",
    zip_path, cnt, sz_c, sz_u);

  unsigned int limit = (cnt > 400) ? 400 : cnt;
  for (i = 0; i < limit && pos + 320 < cap; i++) {
    const ZipEntry * e = mzGetZipEntryAt(&za, i);
    if (!e) continue;
    char esz[32];
    afm_format_size((off_t) e->uncompLen, esz, sizeof(esz));
    int nlen = (int) e->fileNameLen;
    if (nlen > 220) nlen = 220;
    pos += (size_t) snprintf(out + pos, cap - pos, "%8s  %.*s\n", esz, nlen, e->fileName);
  }
  if (cnt > limit && pos + 80 < cap) {
    snprintf(out + pos, cap - pos, "\n... (%u more entries omitted)\n", cnt - limit);
  }

  mzCloseZipArchive(&za);
  aw_textdialog(parent, "ZIP Contents", out, "Close");
  free(out);
}

/* ZIP Extractor: safely extracts archive into <cur_dir>/<zipname>_extracted/ */
void afm_extract_zip(AWINDOWP parent, const char * zip_path, const char * cur_dir, const char * zip_name) {
  char base[256];
  snprintf(base, sizeof(base), "%s", zip_name);
  size_t blen = strlen(base);
  if (blen > 4 && strcasecmp(base + blen - 4, ".zip") == 0) {
    base[blen - 4] = '\0';
  }
  char folder[300];
  snprintf(folder, sizeof(folder), "%s_extracted", base);

  char out_dir[AFM_PATH_MAX];
  afm_join_path(out_dir, sizeof(out_dir), cur_dir, folder);

  char q[512];
  snprintf(q, sizeof(q), "Extract <b>%s</b> into:\n%s ?", zip_name, out_dir);
  if (!aw_confirm(parent, "Extract ZIP", q, "@install", "Extract", "Cancel")) {
    return;
  }

  ZipArchive za;
  if (mzOpenZipArchive(zip_path, &za) != 0) {
    aw_alert(parent, "Extract Error", "Cannot open ZIP archive.", "@alert", NULL);
    return;
  }

  create_directory(out_dir);
  unsigned int cnt = mzZipEntryCount(&za);
  unsigned int extracted = 0;
  unsigned int skipped = 0;
  unsigned int i;

  for (i = 0; i < cnt; i++) {
    const ZipEntry * e = mzGetZipEntryAt(&za, i);
    if (!e || e->fileNameLen == 0) continue;
    char rel[512];
    size_t rlen = (e->fileNameLen < sizeof(rel) - 1) ? e->fileNameLen : (sizeof(rel) - 1);
    memcpy(rel, e->fileName, rlen);
    rel[rlen] = '\0';

    /* Reject path traversal */
    if (rel[0] == '/' || strstr(rel, "..") != NULL) {
      skipped++;
      continue;
    }

    char dst[AFM_PATH_MAX];
    afm_join_path(dst, sizeof(dst), out_dir, rel);

    if (rel[rlen - 1] == '/') {
      create_directory(dst);
      continue;
    }

    /* Ensure parent directory exists */
    char pdir[AFM_PATH_MAX];
    snprintf(pdir, sizeof(pdir), "%s", dst);
    char * slash = strrchr(pdir, '/');
    if (slash && slash > pdir) {
      *slash = '\0';
      create_directory(pdir);
    }

    unlink(dst);
    int fd = creat(dst, 0644);
    if (fd >= 0) {
      if (mzExtractZipEntryToFile(&za, e, fd)) {
        extracted++;
      }
      else {
        skipped++;
      }
      close(fd);
    }
    else {
      skipped++;
    }
  }

  mzCloseZipArchive(&za);
  char msg[512];
  snprintf(msg, sizeof(msg),
    "Extraction finished!\n\n"
    "<b>Extracted files:</b> %u\n"
    "<b>Skipped/Errors:</b> %u\n"
    "<b>Destination:</b>\n%s",
    extracted, skipped, out_dir);
  aw_alert(parent, "ZIP Extracted", msg, "@confirm", NULL);
}

/* Bootloop-Saver: disable or re-enable ALL Magisk/KernelSU/APatch modules in 1 tap */
int afm_set_all_modules_disabled(byte disable_all) {
  DIR * d = opendir("/data/adb/modules");
  if (!d) return -1;
  struct dirent * de;
  int touched = 0;
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] == '.') continue;
    char mdir[AFM_PATH_MAX];
    afm_join_path(mdir, sizeof(mdir), "/data/adb/modules", de->d_name);
    if (!afm_dir_exists(mdir)) continue;
    char flag[AFM_PATH_MAX];
    afm_join_path(flag, sizeof(flag), mdir, "disable");
    if (disable_all) {
      afm_touch_file(flag);
      if (file_exists(flag)) touched++;
    }
    else {
      if (unlink(flag) == 0) touched++;
    }
  }
  closedir(d);
  return touched;
}

/* Quick Reboot Menu (System / Recovery / Bootloader / Fastbootd) */
void afm_quick_reboot_menu(AWINDOWP parent) {
  const char * items[4] = {
    "Reboot System",
    "Reboot Recovery",
    "Reboot Bootloader",
    "Reboot Fastbootd"
  };
  const char * descs[4] = {
    "Normal boot into Android OS",
    "Restart back into Custom Recovery",
    "Restart into Bootloader / Fastboot mode",
    "Restart into userspace Fastbootd"
  };
  int pick = afm_action_sheet(parent, "Quick Reboot", items, descs, 4);
  if (pick < 0 || pick > 3) return;

  char q[256];
  snprintf(q, sizeof(q), "Are you sure you want to:\n<b>%s</b>?", items[pick]);
  if (!aw_confirm(parent, "Confirm Reboot", q, "@alert", "Reboot Now", "Cancel")) {
    return;
  }

  sync();
  usleep(250000);
  if (pick == 0) {
    reboot(RB_AUTOBOOT);
  }
  else if (pick == 1) {
    syscall(__NR_reboot, 0xfee1dead, 672274793, 0xA1B2C3D4, "recovery");
  }
  else if (pick == 2) {
    syscall(__NR_reboot, 0xfee1dead, 672274793, 0xA1B2C3D4, "bootloader");
  }
  else if (pick == 3) {
    syscall(__NR_reboot, 0xfee1dead, 672274793, 0xA1B2C3D4, "fastboot");
  }
  aw_alert(parent, "Reboot Blocked", "Kernel rejected direct reboot syscall in this environment.", "@alert", NULL);
}

/* Backup /tmp/recovery.log to /sdcard/AROMA-Next-recovery.log */
void afm_backup_recovery_log(AWINDOWP parent) {
  const char * src = NULL;
  if (file_exists("/tmp/recovery.log")) src = "/tmp/recovery.log";
  else if (file_exists("/cache/recovery/last_log")) src = "/cache/recovery/last_log";

  if (!src) {
    aw_alert(parent, "Log Not Found", "Neither /tmp/recovery.log nor /cache/recovery/last_log exists.", "@alert", NULL);
    return;
  }

  const char * dst = (access("/sdcard", W_OK) == 0) ? "/sdcard/AROMA-Next-recovery.log" : "/tmp/AROMA-Next-recovery.log";
  if (afm_copy_file(src, dst)) {
    struct stat st;
    char sz[32] = "?";
    if (stat(dst, &st) == 0) afm_format_size(st.st_size, sz, sizeof(sz));
    char msg[384];
    snprintf(msg, sizeof(msg), "Recovery log backed up successfully!\n\n<b>Source:</b> %s\n<b>Saved to:</b> %s\n<b>Size:</b> %s", src, dst, sz);
    aw_alert(parent, "Log Backed Up", msg, "@confirm", NULL);
  }
  else {
    aw_alert(parent, "Backup Failed", "Could not copy recovery log (storage may be encrypted or read-only).", "@alert", NULL);
  }
}

/* Export Hardware & Environment Diagnostic Report */
void afm_export_diagnostics(AWINDOWP parent) {
  const char * dst = (access("/sdcard", W_OK) == 0)
                     ? "/sdcard/AROMA-Next-Diagnostics.txt"
                     : "/tmp/AROMA-Next-Diagnostics.txt";
  FILE * fp = fopen(dst, "wb");
  if (!fp) {
    aw_alert(parent, "Export Failed", "Cannot write diagnostic report (storage not writable).", "@alert", NULL);
    return;
  }

  struct utsname u;
  memset(&u, 0, sizeof(u));
  uname(&u);
  char slot[16] = {0};
  aui_get_slot_suffix(slot, sizeof(slot));
  const char * backend_str = (ag_backend() == 2) ? "DRM/KMS" : ((ag_backend() == 1) ? "fbdev" : "None");

  fprintf(fp, "=== AROMA-Next-Installer (ANI) Hardware Diagnostic Report ===\n");
  fprintf(fp, "Version:  %s %s (Build %s / %s)\n", AROMA_NAME, AROMA_VERSION, AROMA_BUILD, AROMA_BUILD_CN);
  fprintf(fp, "Kernel:   %s %s %s (%s)\n", u.sysname, u.release, u.version, u.machine);
  fprintf(fp, "Display:  %s  %dx%d  dp=%d\n", backend_str, agw(), agh(), agdp());
  fprintf(fp, "Slot:     %s\n", slot[0] ? slot : "(non-A/B)");
  fprintf(fp, "Theme:    %s  |  Accent: %s  |  Font: %s\n\n",
          acfg()->themename[0] ? acfg()->themename : "generic",
          aui_get_user_accent(), aui_get_user_font());

  fprintf(fp, "--- Input Devices (/dev/input/event*) ---\n");
  DIR * d = opendir("/dev/input");
  if (d) {
    struct dirent * de;
    while ((de = readdir(d)) != NULL) {
      if (strncmp(de->d_name, "event", 5) != 0) continue;
      char p[64];
      snprintf(p, sizeof(p), "/dev/input/%s", de->d_name);
      int fd = open(p, O_RDONLY | O_NONBLOCK);
      if (fd >= 0) {
        char name[128] = "unknown";
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);
        fprintf(fp, "  %s: %s\n", p, name);
        close(fd);
      }
    }
    closedir(d);
  }

  fprintf(fp, "\n--- Root Modules (/data/adb/modules) ---\n");
  d = opendir("/data/adb/modules");
  if (d) {
    struct dirent * de;
    int mc = 0;
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] == '.') continue;
      char mp[AFM_PATH_MAX], df[AFM_PATH_MAX];
      afm_join_path(mp, sizeof(mp), "/data/adb/modules", de->d_name);
      if (!afm_dir_exists(mp)) continue;
      afm_join_path(df, sizeof(df), mp, "disable");
      fprintf(fp, "  - %s [%s]\n", de->d_name, file_exists(df) ? "DISABLED" : "ACTIVE");
      mc++;
    }
    if (mc == 0) fprintf(fp, "  (none)\n");
    closedir(d);
  }
  else {
    fprintf(fp, "  (not accessible / encrypted)\n");
  }

  fprintf(fp, "\n--- Active Mounts (/proc/mounts) ---\n");
  FILE * mf = fopen("/proc/mounts", "r");
  if (mf) {
    char line[512];
    int lines = 0;
    while (fgets(line, sizeof(line), mf) && lines < 64) {
      fputs(line, fp);
      lines++;
    }
    fclose(mf);
  }

  fclose(fp);

  char * report = aui_readfromfs((char *) dst);
  if (report) {
    char hdr[320];
    snprintf(hdr, sizeof(hdr), "Saved to: %s", dst);
    aw_textdialog(parent, hdr, report, "Close");
    free(report);
  }
  else {
    char msg[320];
    snprintf(msg, sizeof(msg), "Diagnostic report saved to:\n<b>%s</b>", dst);
    aw_alert(parent, "Diagnostics Exported", msg, "@confirm", NULL);
  }
}

/* ---- Rescue Toolkit: Highlighted Log Viewer & Exporter ---- */
static byte afm_mkdir_p_simple(const char * path) {
  char tmp[AFM_PATH_MAX];
  snprintf(tmp, sizeof(tmp), "%s", path);
  size_t len = strlen(tmp);
  if (len == 0) return 0;
  if (tmp[len - 1] == '/') tmp[len - 1] = '\0';
  char * p;
  for (p = tmp + 1; *p; p++) {
    if (*p == '/') {
      *p = '\0';
      mkdir(tmp, 0755);
      *p = '/';
    }
  }
  if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
    return afm_dir_exists(tmp);
  }
  return 1;
}

static const char * afm_ani_root_dir(void) {
  if (access("/sdcard", W_OK) == 0) return "/sdcard/ANI";
  if (access("/data/media/0", W_OK) == 0) return "/data/media/0/ANI";
  return "/tmp/ANI";
}

static byte afm_ci_contains(const char * hay, const char * needle) {
  if (!hay || !needle || !needle[0]) return 0;
  size_t nlen = strlen(needle);
  const char * p;
  for (p = hay; *p; p++) {
    size_t k = 0;
    while (k < nlen && p[k] && tolower((unsigned char) p[k]) == tolower((unsigned char) needle[k])) {
      k++;
    }
    if (k == nlen) return 1;
  }
  return 0;
}

static char * afm_highlight_log_tail(const char * raw, size_t raw_len) {
  const size_t max_tail = 28 * 1024;
  const char * start = raw;
  size_t len = raw_len;
  if (len > max_tail) {
    start = raw + (len - max_tail);
    const char * nl = strchr(start, '\n');
    if (nl && (size_t)(nl - raw) < raw_len) {
      start = nl + 1;
    }
    len = (size_t)((raw + raw_len) - start);
  }

  size_t cap = len * 2 + 4096;
  char * out = (char *) malloc(cap);
  if (!out) return NULL;
  size_t pos = 0;

  if (start > raw) {
    pos += (size_t) snprintf(out + pos, cap - pos, "<#90CAF9>[Showing last ~28 KB of log]</#>\n\n");
  }

  const char * p = start;
  const char * end = start + len;
  while (p < end && pos + 64 < cap) {
    const char * nl = (const char *) memchr(p, '\n', (size_t)(end - p));
    size_t lsz = nl ? (size_t)(nl - p) : (size_t)(end - p);
    char line[512];
    size_t csz = (lsz < sizeof(line) - 1) ? lsz : (sizeof(line) - 1);
    memcpy(line, p, csz);
    line[csz] = '\0';
    while (csz > 0 && line[csz - 1] == '\r') line[--csz] = '\0';

    /* Neutralize '<' so raw kernel <6> prefixes don't break AROMA rich-text tags */
    size_t j;
    for (j = 0; j < csz; j++) {
      if (line[j] == '<') line[j] = '[';
      else if (line[j] == '>') line[j] = ']';
    }

    byte is_err = (afm_ci_contains(line, "error") ||
                   afm_ci_contains(line, "fail") ||
                   afm_ci_contains(line, "fatal") ||
                   afm_ci_contains(line, "panic") ||
                   afm_ci_contains(line, "avc: denied") ||
                   afm_ci_contains(line, "segfault"));
    byte is_warn = (!is_err && afm_ci_contains(line, "warn"));

    if (is_err) {
      pos += (size_t) snprintf(out + pos, cap - pos, "<#EF5350>%s</#>\n", line);
    }
    else if (is_warn) {
      pos += (size_t) snprintf(out + pos, cap - pos, "<#FFA726>%s</#>\n", line);
    }
    else {
      pos += (size_t) snprintf(out + pos, cap - pos, "%s\n", line);
    }

    p = nl ? (nl + 1) : end;
  }
  out[pos] = '\0';
  return out;
}

static char * afm_read_cmd_output(const char * cmd, size_t max_bytes, size_t * out_len) {
  FILE * p = popen(cmd, "r");
  if (!p) return NULL;
  char * buf = (char *) malloc(max_bytes + 1);
  if (!buf) {
    pclose(p);
    return NULL;
  }
  size_t total = 0;
  char chunk[4096];
  size_t n;
  while ((n = fread(chunk, 1, sizeof(chunk), p)) > 0) {
    if (total + n <= max_bytes) {
      memcpy(buf + total, chunk, n);
      total += n;
    }
    else {
      if (n >= max_bytes) {
        memcpy(buf, chunk + (n - max_bytes), max_bytes);
        total = max_bytes;
      }
      else {
        size_t keep = max_bytes - n;
        memmove(buf, buf + (total - keep), keep);
        memcpy(buf + keep, chunk, n);
        total = max_bytes;
      }
    }
  }
  pclose(p);
  buf[total] = '\0';
  if (out_len) *out_len = total;
  return buf;
}

static byte afm_find_pstore_file(char * out_path, size_t out_sz) {
  static const char * direct[] = {
    "/sys/fs/pstore/console-ramoops-0",
    "/sys/fs/pstore/console-ramoops",
    "/sys/fs/pstore/dmesg-ramoops-0",
    NULL
  };
  int i;
  for (i = 0; direct[i]; i++) {
    if (file_exists(direct[i])) {
      snprintf(out_path, out_sz, "%s", direct[i]);
      return 1;
    }
  }
  DIR * d = opendir("/sys/fs/pstore");
  if (d) {
    struct dirent * de;
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] == '.') continue;
      snprintf(out_path, out_sz, "/sys/fs/pstore/%s", de->d_name);
      closedir(d);
      return 1;
    }
    closedir(d);
  }
  return 0;
}

void afm_log_viewer_menu(AWINDOWP parent) {
  const char * items[4] = {
    "View Recovery Log",
    "View Kernel dmesg (live)",
    "View Crash Log (pstore / ramoops)",
    "Export All Logs to /sdcard/ANI/Logs/"
  };
  const char * descs[4] = {
    "/tmp/recovery.log with ERROR/WARN color highlighting",
    "Live kernel ring buffer with ERROR/WARN highlighting",
    "Last kernel crash log from /sys/fs/pstore/console-ramoops*",
    "Save recovery.log, dmesg, and pstore logs with timestamp"
  };

  int pick = afm_action_sheet(parent, "Log Viewer & Exporter", items, descs, 4);
  if (pick < 0 || pick > 3) return;

  if (pick == 0) {
    const char * src = file_exists("/tmp/recovery.log") ? "/tmp/recovery.log"
                     : (file_exists("/cache/recovery/last_log") ? "/cache/recovery/last_log" : NULL);
    if (!src) {
      aw_alert(parent, "No Recovery Log", "Neither /tmp/recovery.log nor /cache/recovery/last_log exists.", "@info", NULL);
      return;
    }
    FILE * f = fopen(src, "rb");
    if (!f) {
      aw_alert(parent, "Unreadable", "Could not open recovery log.", "@alert", NULL);
      return;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) sz = 0;
    long read_off = (sz > 65536) ? (sz - 65536) : 0;
    size_t rsz = (size_t)(sz - read_off);
    fseek(f, read_off, SEEK_SET);
    char * raw = (char *) malloc(rsz + 1);
    if (raw) {
      size_t got = fread(raw, 1, rsz, f);
      raw[got] = '\0';
      char * rich = afm_highlight_log_tail(raw, got);
      if (rich) {
        aw_textdialog(parent, (char *) src, rich, "Close");
        free(rich);
      }
      free(raw);
    }
    fclose(f);
  }
  else if (pick == 1) {
    size_t dlen = 0;
    char * raw = afm_read_cmd_output("dmesg 2>&1", 65536, &dlen);
    if (!raw || dlen == 0) {
      free(raw);
      aw_alert(parent, "dmesg Unavailable", "Kernel dmesg returned no output or permission was denied.", "@alert", NULL);
      return;
    }
    char * rich = afm_highlight_log_tail(raw, dlen);
    free(raw);
    if (rich) {
      aw_textdialog(parent, "Kernel dmesg (Highlighted)", rich, "Close");
      free(rich);
    }
  }
  else if (pick == 2) {
    char ppath[256] = "";
    if (!afm_find_pstore_file(ppath, sizeof(ppath))) {
      aw_alert(parent, "No Crash Logs", "No files found under /sys/fs/pstore/ (no recent kernel panic).", "@info", NULL);
      return;
    }
    FILE * f = fopen(ppath, "rb");
    if (!f) {
      aw_alert(parent, "Unreadable", ppath, "@alert", NULL);
      return;
    }
    char * raw = (char *) malloc(65537);
    if (raw) {
      size_t got = fread(raw, 1, 65536, f);
      raw[got] = '\0';
      char * rich = afm_highlight_log_tail(raw, got);
      if (rich) {
        aw_textdialog(parent, ppath, rich, "Close");
        free(rich);
      }
      free(raw);
    }
    fclose(f);
  }
  else if (pick == 3) {
    char dir[AFM_PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/Logs", afm_ani_root_dir());
    if (!afm_mkdir_p_simple(dir)) {
      aw_alert(parent, "Export Failed", "Could not create Logs directory (storage may be encrypted).", "@alert", NULL);
      return;
    }
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", &tmv);

    int saved = 0;
    char out[AFM_PATH_MAX];
    if (file_exists("/tmp/recovery.log")) {
      snprintf(out, sizeof(out), "%s/recovery_%s.log", dir, ts);
      if (afm_copy_file("/tmp/recovery.log", out)) saved++;
    }
    {
      size_t dlen = 0;
      char * dm = afm_read_cmd_output("dmesg 2>&1", 256 * 1024, &dlen);
      if (dm && dlen > 0) {
        snprintf(out, sizeof(out), "%s/dmesg_%s.log", dir, ts);
        FILE * f = fopen(out, "wb");
        if (f) {
          fwrite(dm, 1, dlen, f);
          fclose(f);
          saved++;
        }
      }
      free(dm);
    }
    {
      char ppath[256] = "";
      if (afm_find_pstore_file(ppath, sizeof(ppath))) {
        snprintf(out, sizeof(out), "%s/pstore_%s.log", dir, ts);
        if (afm_copy_file(ppath, out)) saved++;
      }
    }
    if (file_exists("/tmp/ani-drm.log")) {
      snprintf(out, sizeof(out), "%s/ani-drm_%s.log", dir, ts);
      if (afm_copy_file("/tmp/ani-drm.log", out)) saved++;
    }
    char msg[512];
    snprintf(msg, sizeof(msg), "Exported <b>%d</b> log file(s) to:\n\n<b>%s</b>", saved, dir);
    aw_alert(parent, "Logs Exported", msg, "@confirm", NULL);
  }
}

/* ---- Rescue Toolkit: Partition / Slot Info & Raw Boot Image Backup ---- */
static byte afm_find_block_part(const char * base, const char * slot, char * out, size_t out_sz) {
  static const char * prefixes[] = {
    "/dev/block/by-name",
    "/dev/block/bootdevice/by-name",
    "/dev/block/platform/soc/by-name",
    NULL
  };
  int i;
  if (slot && slot[0]) {
    for (i = 0; prefixes[i]; i++) {
      snprintf(out, out_sz, "%s/%s%s", prefixes[i], base, slot);
      if (access(out, R_OK) == 0) return 1;
    }
  }
  for (i = 0; prefixes[i]; i++) {
    snprintf(out, out_sz, "%s/%s", prefixes[i], base);
    if (access(out, R_OK) == 0) return 1;
  }
  out[0] = '\0';
  return 0;
}

static void afm_format_mount_free(const char * path, char * out, size_t out_sz) {
  struct statvfs sv;
  if (statvfs(path, &sv) != 0 || sv.f_blocks == 0) {
    snprintf(out, out_sz, "unavailable");
    return;
  }
  unsigned long long total = (unsigned long long) sv.f_blocks * (unsigned long long) sv.f_frsize;
  unsigned long long avail = (unsigned long long) sv.f_bavail * (unsigned long long) sv.f_frsize;
  char tbuf[32], abuf[32];
  afm_format_size((off_t) total, tbuf, sizeof(tbuf));
  afm_format_size((off_t) avail, abuf, sizeof(abuf));
  snprintf(out, out_sz, "%s free / %s total", abuf, tbuf);
}

static byte afm_dump_raw_partition(const char * src_dev, const char * dst_img, unsigned long long * out_bytes) {
  int rfd = open(src_dev, O_RDONLY);
  if (rfd < 0) return 0;
  int wfd = open(dst_img, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (wfd < 0) {
    close(rfd);
    return 0;
  }
  unsigned char * buf = (unsigned char *) malloc(65536);
  if (!buf) {
    close(rfd);
    close(wfd);
    return 0;
  }
  unsigned long long total = 0;
  const unsigned long long max_part = 256ULL * 1024ULL * 1024ULL;
  byte ok = 1;
  while (total < max_part) {
    ssize_t n = read(rfd, buf, 65536);
    if (n == 0) break;
    if (n < 0) {
      if (errno == EINTR) continue;
      ok = 0;
      break;
    }
    ssize_t off = 0;
    while (off < n) {
      ssize_t w = write(wfd, buf + off, (size_t)(n - off));
      if (w < 0) {
        if (errno == EINTR) continue;
        ok = 0;
        break;
      }
      off += w;
    }
    if (!ok) break;
    total += (unsigned long long) n;
  }
  free(buf);
  close(rfd);
  fsync(wfd);
  close(wfd);
  if (out_bytes) *out_bytes = total;
  return (ok && total > 0) ? 1 : 0;
}

void afm_partition_backup_menu(AWINDOWP parent) {
  char slot[16] = "";
  aui_get_slot_suffix(slot, sizeof(slot));
  const char * active_slot   = (strcmp(slot, "_a") == 0) ? "Slot A (_a)"
                             : ((strcmp(slot, "_b") == 0) ? "Slot B (_b)" : "Non-A/B (Single Slot)");
  const char * inactive_slot = (strcmp(slot, "_a") == 0) ? "Slot B (_b)"
                             : ((strcmp(slot, "_b") == 0) ? "Slot A (_a)" : "N/A");

  char boot_dev[256] = "", init_boot_dev[256] = "", dtbo_dev[256] = "";
  byte has_boot = afm_find_block_part("boot", slot, boot_dev, sizeof(boot_dev));
  byte has_init = afm_find_block_part("init_boot", slot, init_boot_dev, sizeof(init_boot_dev));
  byte has_dtbo = afm_find_block_part("dtbo", slot, dtbo_dev, sizeof(dtbo_dev));

  const char * items[2] = {
    "View Partition & Slot Info Card",
    "1-Tap Raw Backup (boot + init_boot + dtbo)"
  };
  const char * descs[2] = {
    "Inspect A/B slots, free /data & /sdcard storage, and boot block devices",
    "Dump active-slot raw images to /sdcard/ANI/Backups/<slot>_timestamp/"
  };
  int pick = afm_action_sheet(parent, "Partitions & Boot Backup", items, descs, 2);
  if (pick < 0 || pick > 1) return;

  if (pick == 0) {
    char data_free[96], sd_free[96];
    afm_format_mount_free("/data", data_free, sizeof(data_free));
    afm_format_mount_free((access("/sdcard", R_OK) == 0) ? "/sdcard" : "/data/media/0", sd_free, sizeof(sd_free));

    char card[1536];
    snprintf(card, sizeof(card),
             "<b>A/B Slot Status</b>\n"
             "  • Active Slot   : <b>%s</b>\n"
             "  • Inactive Slot : %s\n\n"
             "<b>Storage Capacity</b>\n"
             "  • /data         : %s\n"
             "  • /sdcard       : %s\n\n"
             "<b>Active Boot Block Devices</b>\n"
             "  • boot          : %s\n"
             "  • init_boot     : %s\n"
             "  • dtbo          : %s\n\n"
             "<b>Hardware Capabilities</b>\n"
             "  • Backlight     : %s\n"
             "  • Haptics       : %s\n"
             "  • ALSA Audio    : %s\n"
             "  • Touch Rot     : %d deg",
             active_slot, inactive_slot,
             data_free, sd_free,
             has_boot ? boot_dev : "(not found)",
             has_init ? init_boot_dev : "(not present — Legacy / non-GKI)",
             has_dtbo ? dtbo_dev : "(not present)",
             ani_brightness_available() ? "Supported" : "Unavailable",
             ani_haptics_available() ? "Supported" : "Unavailable",
             ani_audio_available() ? "Supported" : "Unavailable",
             ani_settings_get_touch_rot());
    aw_textdialog(parent, "Partition & Slot Info", card, "Close");
    return;
  }

  /* 1-Tap Raw Backup */
  if (!has_boot && !has_init && !has_dtbo) {
    aw_alert(parent, "No Boot Partitions", "Could not locate boot/init_boot/dtbo under /dev/block/by-name.", "@alert", NULL);
    return;
  }

  char q[512];
  snprintf(q, sizeof(q),
           "Create a raw safety backup of active-slot images?\n\n"
           "<b>Slot:</b> %s\n"
           "<b>Targets:</b>%s%s%s\n\n"
           "Saved to <b>%s/Backups/</b>.",
           active_slot,
           has_boot ? " boot" : "",
           has_init ? " init_boot" : "",
           has_dtbo ? " dtbo" : "",
           afm_ani_root_dir());
  if (!aw_confirm(parent, "Raw Boot Backup", q, "@confirm", "Backup Now", "Cancel")) {
    return;
  }

  time_t now = time(NULL);
  struct tm tmv;
  localtime_r(&now, &tmv);
  char ts[32];
  strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", &tmv);

  char dir[AFM_PATH_MAX];
  snprintf(dir, sizeof(dir), "%s/Backups/slot%s_%s",
           afm_ani_root_dir(), slot[0] ? slot : "_single", ts);
  if (!afm_mkdir_p_simple(dir)) {
    aw_alert(parent, "Backup Failed", "Cannot create backup folder (storage may be encrypted or read-only).", "@alert", NULL);
    return;
  }

  ag_setbusy_withtext("Dumping boot images...");
  char summary[1024];
  size_t pos = (size_t) snprintf(summary, sizeof(summary), "<b>Backup Directory:</b>\n%s\n\n", dir);
  int dumped = 0;

  struct {
    const char * name;
    const char * dev;
    byte avail;
  } targets[3] = {
    { "boot",      boot_dev,      has_boot },
    { "init_boot", init_boot_dev, has_init },
    { "dtbo",      dtbo_dev,      has_dtbo },
  };

  int ti;
  for (ti = 0; ti < 3; ti++) {
    if (!targets[ti].avail) continue;
    char img[AFM_PATH_MAX];
    snprintf(img, sizeof(img), "%s/%s%s.img", dir, targets[ti].name, slot);
    unsigned long long bytes = 0;
    if (afm_dump_raw_partition(targets[ti].dev, img, &bytes)) {
      char sz[32];
      afm_format_size((off_t) bytes, sz, sizeof(sz));
      pos += (size_t) snprintf(summary + pos, sizeof(summary) - pos,
                               "<#66BB6A>• %s%s.img — OK (%s)</#>\n",
                               targets[ti].name, slot, sz);
      dumped++;
    }
    else {
      pos += (size_t) snprintf(summary + pos, sizeof(summary) - pos,
                               "<#EF5350>• %s%s.img — FAILED</#>\n",
                               targets[ti].name, slot);
    }
  }

  ani_audio_play(dumped > 0 ? "done" : "warn");
  aw_alert(parent, dumped > 0 ? "Boot Backup Complete" : "Boot Backup Failed",
           summary, dumped > 0 ? "@confirm" : "@alert", NULL);
}

/* ---- Rescue Toolkit: USB-C LAN / Network Probe ---- */
void afm_network_probe_tool(AWINDOWP parent) {
  ag_setbusy_withtext("Probing USB-C LAN / Network...");
  char iface[96] = "";
  byte online = ani_net_probe(1, iface, sizeof(iface));

  char msg[768];
  if (online) {
    ani_audio_play("ok");
    snprintf(msg, sizeof(msg),
             "<#66BB6A><b>Internet Connection Active!</b></#>\n\n"
             "<b>Interface:</b> %s\n"
             "<b>Details:</b> %s\n\n"
             "Online AROMA-Next modules can download assets directly in Recovery.",
             iface, ani_net_last_detail());
    aw_alert(parent, "Network Online", msg, "@confirm", NULL);
  }
  else {
    ani_audio_play("warn");
    snprintf(msg, sizeof(msg),
             "<#EF5350><b>Offline — No USB-C LAN / Internet</b></#>\n\n"
             "<b>Interface:</b> %s\n"
             "<b>Details:</b> %s\n\n"
             "If your recovery lacks USB-C Ethernet drivers, online modules <b>MUST</b> be installed in "
             "<b>Android App Mode (BOOTMODE=1)</b> via Magisk, KernelSU, or APatch Manager.",
             iface, ani_net_last_detail());
    aw_alert(parent, "Network Offline", msg, "@alert", NULL);
  }
}

/* Item action sheet for a file or folder. Returns 1 if directory should reload. */
static byte afm_handle_item_actions(AWINDOWP parent, const char * cur_dir,
                                    const AFM_ENTRY * e, char * nav_target, size_t nav_sz) {
  const char * items[10];
  const char * descs[10];
  int codes[10];
  int n = 0;

  if (e->is_dir) {
    items[n] = "Open Folder";
    descs[n] = "Browse contents of this folder";
    codes[n++] = 1;
  }
  else {
    if (afm_is_zip_file(e->name)) {
      items[n] = "Inspect ZIP Contents";
      descs[n] = "List files and sizes inside this archive";
      codes[n++] = 9;

      items[n] = "Extract ZIP Here";
      descs[n] = "Unpack archive into a subfolder here";
      codes[n++] = 10;
    }
    items[n] = "View / Edit Text";
    descs[n] = "Open in built-in line viewer & editor";
    codes[n++] = 2;
  }

  items[n] = "Copy";
  descs[n] = "Copy to clipboard (use Tools -> Paste Here)";
  codes[n++] = 3;

  items[n] = "Cut (Move)";
  descs[n] = "Cut to clipboard (use Tools -> Paste Here)";
  codes[n++] = 4;

  items[n] = "Rename";
  descs[n] = "Change name using touch keyboard";
  codes[n++] = 5;

  items[n] = "Permissions (chmod)";
  descs[n] = "Change read/write/execute permissions";
  codes[n++] = 6;

  items[n] = "Delete";
  descs[n] = e->is_dir ? "Recursively delete folder and contents" : "Delete this file permanently";
  codes[n++] = 7;

  items[n] = "Properties";
  descs[n] = "Path, size, permissions, mount status";
  codes[n++] = 8;

  int pick = afm_action_sheet(parent, e->name, items, descs, n);
  if (pick < 0 || pick >= n) return 0;

  switch (codes[pick]) {
    case 9:
      afm_inspect_zip(parent, e->fullpath);
      return 0;
    case 10:
      afm_extract_zip(parent, e->fullpath, cur_dir, e->name);
      return 1;
    case 1:
      if (nav_target && nav_sz > 0) {
        snprintf(nav_target, nav_sz, "%s", e->fullpath);
      }
      return 2;
    case 2:
      afm_text_editor(parent, e->fullpath);
      return 1;
    case 3:
      afm_clip_mode = AFM_CLIP_COPY;
      snprintf(afm_clip_path, sizeof(afm_clip_path), "%s", e->fullpath);
      snprintf(afm_clip_name, sizeof(afm_clip_name), "%s", e->name);
      return 1;
    case 4:
      afm_clip_mode = AFM_CLIP_CUT;
      snprintf(afm_clip_path, sizeof(afm_clip_path), "%s", e->fullpath);
      snprintf(afm_clip_name, sizeof(afm_clip_name), "%s", e->name);
      return 1;
    case 5: {
      char newname[256];
      if (afm_input_dialog(parent, "Rename Item", e->name, newname, sizeof(newname))) {
        if (newname[0] != '\0' && strchr(newname, '/') == NULL) {
          char dst[AFM_PATH_MAX];
          afm_join_path(dst, sizeof(dst), cur_dir, newname);
          if (rename(e->fullpath, dst) != 0) {
            char err[256];
            snprintf(err, sizeof(err), "Rename failed:\n%s", strerror(errno));
            aw_alert(parent, "Rename Error", err, "@alert", NULL);
          }
          return 1;
        }
      }
      return 0;
    }
    case 6:
      afm_chmod_dialog(parent, e);
      return 1;
    case 7: {
      char q[320];
      snprintf(q, sizeof(q), "Permanently delete:\n<b>%s</b>\n\nThis cannot be undone!", e->fullpath);
      if (aw_confirm(parent, "Confirm Delete", q, "@alert", "Delete", "Cancel")) {
        if (!afm_delete_recursive(e->fullpath)) {
          char err[256];
          snprintf(err, sizeof(err), "Delete failed:\n%s", strerror(errno));
          aw_alert(parent, "Delete Error", err, "@alert", NULL);
        }
        else if (afm_clip_mode != AFM_CLIP_NONE && strcmp(afm_clip_path, e->fullpath) == 0) {
          afm_clip_mode = AFM_CLIP_NONE;
          afm_clip_path[0] = '\0';
        }
        return 1;
      }
      return 0;
    }
    case 8:
      afm_show_properties(parent, e);
      return 0;
  }
  return 0;
}

/**************************[ MAIN FILE MANAGER LOOP ]**************************/

