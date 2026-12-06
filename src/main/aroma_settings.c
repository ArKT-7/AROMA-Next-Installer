/*
 * AROMA-Next-Installer (ANI) — Persistent Settings, Backlight Brightness & .anipreset Manager
 * Copyright (C) 2026 Miustone
 * Licensed under the Apache License 2.0
 */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../aroma.h"

/* Runtime settings (persisted in .aroma-next.conf) */
static byte g_cfg_loaded   = 0;
static byte g_haptics_on   = 1;
static byte g_sound_on     = 1;
static char g_sound_pack[64] = "ani";
static int  g_touch_rot    = 0;   /* 0, 90, 180, 270 */
static int  g_ui_scale     = 100; /* 100 = Balanced Auto Default */
static int  g_font_scale   = 100; /* 100 = Balanced Auto Default */

/* Backlight sysfs cache + Android DisplayManager override cache */
static byte g_bl_probed    = 0;
static byte g_bl_avail     = 0;
static char g_bl_path[256] = {0};
static int  g_bl_max       = 255;
static int  g_bl_and_pct   = -1;

/* --------------------------------------------------------------------------
 * Persistent Configuration (.aroma-next.conf)
 * Search order: /sdcard/.aroma-next.conf -> /data/media/0/.aroma-next.conf -> /data/adb/.aroma-next.conf
 * -------------------------------------------------------------------------- */
static const char * const CONF_CANDIDATES[] = {
  "/sdcard/.aroma-next.conf",
  "/data/media/0/.aroma-next.conf",
  "/data/adb/.aroma-next.conf",
  NULL
};

static byte dir_is_writable(const char * dir) {
  if (!ani_dir_is_mounted(dir)) return 0;
  return (access(dir, W_OK) == 0) ? 1 : 0;
}

static const char * ani_conf_write_path(void) {
  if (dir_is_writable("/sdcard"))        return "/sdcard/.aroma-next.conf";
  if (dir_is_writable("/data/media/0"))  return "/data/media/0/.aroma-next.conf";
  if (dir_is_writable("/data/adb"))      return "/data/adb/.aroma-next.conf";
  return NULL;
}

byte ani_settings_get_haptics(void)  { return g_haptics_on; }
byte ani_settings_get_sound(void)    { return g_sound_on; }
const char * ani_settings_get_sound_pack(void) { return g_sound_pack; }
int  ani_settings_get_touch_rot(void){ return g_touch_rot; }
int  ani_settings_get_ui_scale(void) { return g_ui_scale; }
int  ani_settings_get_font_scale(void) { return g_font_scale; }

void ani_settings_set_haptics(byte on) {
  g_haptics_on = on ? 1 : 0;
  ani_settings_save();
}

void ani_settings_set_sound(byte on) {
  g_sound_on = on ? 1 : 0;
  ani_settings_save();
}

void ani_settings_set_sound_pack_nosave(const char * pack) {
  if (!pack || !pack[0]) return;
  if (strcmp(pack, "silent") == 0) {
    g_sound_on = 0;
    return;
  }
  snprintf(g_sound_pack, sizeof(g_sound_pack), "%s", pack);
  g_sound_on = 1;
}

void ani_settings_set_sound_pack(const char * pack) {
  ani_settings_set_sound_pack_nosave(pack);
  ani_settings_save();
}

void ani_settings_set_touch_rot(int deg) {
  deg = ((deg % 360) + 360) % 360;
  if (deg != 0 && deg != 90 && deg != 180 && deg != 270) deg = 0;
  g_touch_rot = deg;
  ag_set_rotation(deg);
  ani_settings_save();
}

int ani_settings_cycle_touch_rot(void) {
  int next = (g_touch_rot + 90) % 360;
  ani_settings_set_touch_rot(next);
  return next;
}

void ani_settings_set_ui_scale_nosave(int pct) {
  if (pct < 60 || pct > 200) pct = 100;
  g_ui_scale = pct;
  ag_set_ui_scale(g_ui_scale);
  aui_request_font_refresh();
}

void ani_settings_set_ui_scale(int pct) {
  ani_settings_set_ui_scale_nosave(pct);
  ani_settings_save();
}

void ani_settings_set_font_scale_nosave(int pct) {
  if (pct < 60 || pct > 200) pct = 100;
  g_font_scale = pct;
  aui_request_font_refresh();
}

void ani_settings_set_font_scale(int pct) {
  ani_settings_set_font_scale_nosave(pct);
  ani_settings_save();
}

static const char * ani_font_file_for_id(const char * id) {
  if (!id) return NULL;
  if (strcmp(id, "googlesans") == 0) return "GoogleSans-Regular.ttf";
  if (strcmp(id, "roboto")     == 0) return "Roboto-Regular.ttf";
  if (strcmp(id, "inter")      == 0) return "Inter-Regular.ttf";
  if (strcmp(id, "jakarta")    == 0) return "PlusJakartaSans-Regular.ttf";
  if (strcmp(id, "outfit")     == 0) return "Outfit-Regular.ttf";
  if (strcmp(id, "ubuntu")     == 0) return "Ubuntu-Regular.ttf";
  if (strcmp(id, "jetbrains")  == 0) return "JetBrainsMono-Regular.ttf";
  return NULL;
}

void ani_settings_load(void) {
  if (g_cfg_loaded) return;
  g_cfg_loaded = 1;

  FILE * fp = NULL;
  int i;
  for (i = 0; CONF_CANDIDATES[i] != NULL; i++) {
    fp = fopen(CONF_CANDIDATES[i], "rb");
    if (fp != NULL) break;
  }
  if (fp == NULL) return;

  char saved_theme[64] = {0};
  char saved_accent[64] = {0};
  char saved_font[64] = {0};
  char saved_font_file[128] = {0};
  char saved_trans[32] = {0};

  char line[256];
  while (fgets(line, sizeof(line), fp) != NULL) {
    char * nl = strpbrk(line, "\r\n");
    if (nl) *nl = '\0';
    if (line[0] == '\0' || line[0] == '#') continue;
    char * eq = strchr(line, '=');
    if (!eq) continue;
    *eq = '\0';
    const char * k = line;
    const char * v = eq + 1;

    if (strcmp(k, "theme") == 0 && v[0] != '\0') {
      snprintf(saved_theme, sizeof(saved_theme), "%s", v);
    } else if (strcmp(k, "accent") == 0 && v[0] != '\0') {
      snprintf(saved_accent, sizeof(saved_accent), "%s", v);
    } else if (strcmp(k, "font") == 0 && v[0] != '\0') {
      snprintf(saved_font, sizeof(saved_font), "%s", v);
    } else if (strcmp(k, "font_file") == 0 && v[0] != '\0') {
      snprintf(saved_font_file, sizeof(saved_font_file), "%s", v);
    } else if (strcmp(k, "transition") == 0 && v[0] != '\0') {
      snprintf(saved_trans, sizeof(saved_trans), "%s", v);
    } else if (strcmp(k, "haptics") == 0) {
      g_haptics_on = (v[0] != '0') ? 1 : 0;
    } else if (strcmp(k, "sound") == 0) {
      g_sound_on = (v[0] != '0') ? 1 : 0;
    } else if (strcmp(k, "sound_pack") == 0 && v[0] != '\0') {
      snprintf(g_sound_pack, sizeof(g_sound_pack), "%s", v);
    } else if (strcmp(k, "touch_rot") == 0) {
      int r = atoi(v);
      if (r == 0 || r == 90 || r == 180 || r == 270) g_touch_rot = r;
    } else if (strcmp(k, "ui_scale") == 0) {
      int sc = atoi(v);
      if (sc >= 60 && sc <= 200) g_ui_scale = sc;
    } else if (strcmp(k, "font_scale") == 0) {
      int fs = atoi(v);
      if (fs >= 60 && fs <= 200) g_font_scale = fs;
    }
  }
  fclose(fp);

  /* Apply persisted appearance choices (suppressing re-save while loading) */
  if (g_ui_scale != 100) {
    ani_settings_set_ui_scale_nosave(g_ui_scale);
  }
  if (g_font_scale != 100) {
    ani_settings_set_font_scale_nosave(g_font_scale);
  }
  if (saved_theme[0] != '\0' && aui_theme_exists(saved_theme)) {
    aui_set_user_theme_nosave(saved_theme);
  }
  if (saved_accent[0] != '\0') {
    aui_set_user_accent_nosave(saved_accent);
  }
  if (saved_font[0] != '\0') {
    const char * ffile = saved_font_file[0] ? saved_font_file : ani_font_file_for_id(saved_font);
    if (ffile && aui_font_exists(ffile)) {
      aui_set_user_font_nosave(saved_font, ffile);
    }
  }
  if (saved_trans[0] != '\0') {
    aui_set_user_transition_nosave(saved_trans);
  }
  if (g_touch_rot != 0) {
    ag_set_rotation(g_touch_rot);
  }
}

void ani_settings_save(void) {
  const char * path = ani_conf_write_path();
  if (path == NULL) return;

  FILE * fp = fopen(path, "wb");
  if (fp == NULL) return;

  const char * cur_theme  = acfg()->themename[0] ? acfg()->themename : "amoled";
  const char * cur_accent = aui_get_user_accent();
  const char * cur_font   = aui_get_user_font();
  const char * cur_ffile  = ani_font_file_for_id(cur_font);
  const char * cur_trans  = aui_get_user_transition();

  fprintf(fp, "# AROMA-Next-Installer Persistent Preferences\n");
  fprintf(fp, "theme=%s\n",      cur_theme  ? cur_theme  : "amoled");
  fprintf(fp, "accent=%s\n",     cur_accent ? cur_accent : "default");
  fprintf(fp, "font=%s\n",       cur_font   ? cur_font   : "googlesans");
  if (cur_ffile) {
    fprintf(fp, "font_file=%s\n", cur_ffile);
  }
  fprintf(fp, "transition=%s\n", cur_trans  ? cur_trans  : "fade");
  fprintf(fp, "haptics=%d\n",    (int) g_haptics_on);
  fprintf(fp, "sound=%d\n",      (int) g_sound_on);
  fprintf(fp, "sound_pack=%s\n", g_sound_pack[0] ? g_sound_pack : "ani");
  fprintf(fp, "touch_rot=%d\n",  g_touch_rot);
  fprintf(fp, "ui_scale=%d\n",   g_ui_scale);
  fprintf(fp, "font_scale=%d\n", g_font_scale);
  fclose(fp);
  chmod(path, 0644);
}

/* --------------------------------------------------------------------------
 * Backlight Brightness Control (5% minimum OLED safety floor)
 * -------------------------------------------------------------------------- */
static int read_int_file(const char * path, int def_val) {
  FILE * fp = fopen(path, "rb");
  if (!fp) return def_val;
  char buf[32] = {0};
  int v = def_val;
  if (fgets(buf, sizeof(buf), fp) != NULL) {
    v = atoi(buf);
  }
  fclose(fp);
  return v;
}

static void ani_brightness_probe(void) {
  if (g_bl_probed) return;
  g_bl_probed = 1;
  g_bl_avail  = 0;

  /* 1. Scan /sys/class/backlight/<node>/brightness */
  DIR * d = opendir("/sys/class/backlight");
  if (d != NULL) {
    struct dirent * ent;
    while ((ent = readdir(d)) != NULL) {
      if (ent->d_name[0] == '.') continue;
      char bp[256], mp[256];
      snprintf(bp, sizeof(bp), "/sys/class/backlight/%s/brightness", ent->d_name);
      snprintf(mp, sizeof(mp), "/sys/class/backlight/%s/max_brightness", ent->d_name);
      if (access(bp, R_OK | W_OK) == 0) {
        int mx = read_int_file(mp, 255);
        if (mx < 10) mx = 255;
        snprintf(g_bl_path, sizeof(g_bl_path), "%s", bp);
        g_bl_max   = mx;
        g_bl_avail = 1;
        break;
      }
    }
    closedir(d);
  }

  /* 2. Fallback: /sys/class/leds/lcd-backlight/brightness */
  if (!g_bl_avail) {
    const char * fb_b = "/sys/class/leds/lcd-backlight/brightness";
    const char * fb_m = "/sys/class/leds/lcd-backlight/max_brightness";
    if (access(fb_b, R_OK | W_OK) == 0) {
      int mx = read_int_file(fb_m, 255);
      if (mx < 10) mx = 255;
      snprintf(g_bl_path, sizeof(g_bl_path), "%s", fb_b);
      g_bl_max   = mx;
      g_bl_avail = 1;
    }
  }
}

byte ani_brightness_available(void) {
  if (ag_android_is_active()) return 1;
  ani_brightness_probe();
  return g_bl_avail;
}

int ani_brightness_get_pct(void) {
  if (ag_android_is_active() && g_bl_and_pct >= 5) {
    return g_bl_and_pct;
  }
  ani_brightness_probe();
  if (!g_bl_avail || g_bl_max <= 0) return 50;
  int cur = read_int_file(g_bl_path, g_bl_max / 2);
  int pct = (cur * 100 + g_bl_max / 2) / g_bl_max;
  if (pct < 5)   pct = 5;
  if (pct > 100) pct = 100;
  return pct;
}

byte ani_brightness_set_pct(int pct) {
  if (pct < 5)   pct = 5;    /* 5% minimum OLED protection */
  if (pct > 100) pct = 100;

  /* In booted Android (BOOTMODE=1), route through IDisplayManager.setTemporaryBrightness
   * so Android's Adaptive Brightness (DisplayPowerController) never overwrites our slider! */
  if (ag_android_is_active()) {
    g_bl_and_pct = pct;
    return ag_android_set_brightness(pct);
  }

  ani_brightness_probe();
  if (!g_bl_avail || g_bl_max <= 0) return 0;
  int raw = (pct * g_bl_max + 50) / 100;
  int floor_raw = (g_bl_max * 5 + 99) / 100;
  if (floor_raw < 1) floor_raw = 1;
  if (raw < floor_raw) raw = floor_raw;
  if (raw > g_bl_max)  raw = g_bl_max;

  FILE * fp = fopen(g_bl_path, "wb");
  if (!fp) return 0;
  fprintf(fp, "%d\n", raw);
  fclose(fp);
  return 1;
}

/* --------------------------------------------------------------------------
 * 1-Tap .anipreset Export & Reload (100% compatible with BOOTMODE=1 --preset)
 * Stored at /sdcard/ANI/<Project>/<name>.anipreset
 * -------------------------------------------------------------------------- */
static void ani_mkdir_p(const char * dir) {
  char tmp[512];
  snprintf(tmp, sizeof(tmp), "%s", dir);
  size_t len = strlen(tmp);
  if (len == 0) return;
  size_t i;
  for (i = 1; i < len; i++) {
    if (tmp[i] == '/') {
      tmp[i] = '\0';
      mkdir(tmp, 0755);
      tmp[i] = '/';
    }
  }
  mkdir(tmp, 0755);
}

static byte ani_is_internal_or_secret_prop(const char * fname) {
  if (!fname) return 1;
  if (strcmp(fname, "env.prop")      == 0 ||
      strcmp(fname, "probe.prop")    == 0 ||
      strcmp(fname, "scan.prop")     == 0 ||
      strcmp(fname, "summary.prop")  == 0 ||
      strcmp(fname, "manifest.prop") == 0 ||
      strcmp(fname, "apatch_key.prop") == 0) {
    return 1;
  }
  if (strstr(fname, "secret") != NULL ||
      strstr(fname, "passwd") != NULL ||
      strstr(fname, "superkey") != NULL) {
    return 1;
  }
  return 0;
}

static byte ani_is_secret_key(const char * key) {
  if (!key) return 1;
  if (strstr(key, "superkey") != NULL ||
      strstr(key, "password") != NULL ||
      strstr(key, "secret")   != NULL ||
      strstr(key, "token")    != NULL) {
    return 1;
  }
  return 0;
}

byte ani_preset_resolve_path(const char * name, char * out_path, size_t out_sz, byte for_write) {
  if (!out_path || out_sz == 0) return 0;
  char proj[96];
  ani_log_project_name(proj, sizeof(proj));
  const char * base = (name && name[0]) ? name : "default";

  /* Allow explicit absolute path */
  if (base[0] == '/') {
    snprintf(out_path, out_sz, "%s", base);
    return 1;
  }

  char clean_name[96];
  ani_log_sanitize_project(base, clean_name, sizeof(clean_name));

  static const char * const ROOTS[] = {
    "/sdcard/ANI",
    "/data/media/0/ANI",
    "/data/adb/ANI",
    NULL
  };

  int i;
  for (i = 0; ROOTS[i] != NULL; i++) {
    char dir[320];
    snprintf(dir, sizeof(dir), "%s/%s", ROOTS[i], proj);
    char full[420];
    if (strstr(clean_name, ".anipreset") != NULL) {
      snprintf(full, sizeof(full), "%s/%s", dir, clean_name);
    } else {
      snprintf(full, sizeof(full), "%s/%s.anipreset", dir, clean_name);
    }
    if (for_write) {
      /* Check parent root mount exists & is writable */
      char parent[64];
      snprintf(parent, sizeof(parent), "%s", ROOTS[i]);
      char * sl = strrchr(parent, '/');
      if (sl) *sl = '\0';
      if (dir_is_writable(parent)) {
        ani_mkdir_p(dir);
        snprintf(out_path, out_sz, "%s", full);
        return 1;
      }
    } else {
      struct stat st;
      if (stat(full, &st) == 0 && S_ISREG(st.st_mode)) {
        snprintf(out_path, out_sz, "%s", full);
        return 1;
      }
    }
  }
  return 0;
}

int ani_preset_save(const char * name, char * saved_path, size_t saved_sz) {
  char path[420];
  if (!ani_preset_resolve_path(name, path, sizeof(path), 1)) {
    return -1;
  }

  DIR * d = opendir(AROMA_TMP);
  if (!d) return -1;

  FILE * out = fopen(path, "wb");
  if (!out) {
    closedir(d);
    return -1;
  }

  char proj[96];
  ani_log_project_name(proj, sizeof(proj));
  time_t now = time(NULL);
  struct tm * tmv = localtime(&now);
  char tbuf[32] = "unknown";
  if (tmv) strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", tmv);

  fprintf(out, "# AROMA-Next Preset (.anipreset) — Project: %s\n", proj);
  fprintf(out, "# Saved: %s | Compatible with BOOTMODE=1 --preset / AROMA_PRESET\n", tbuf);

  int count = 0;
  struct dirent * ent;
  while ((ent = readdir(d)) != NULL) {
    const char * fn = ent->d_name;
    size_t flen = strlen(fn);
    if (flen < 6 || strcmp(fn + flen - 5, ".prop") != 0) continue;
    if (ani_is_internal_or_secret_prop(fn)) continue;

    char full[384];
    snprintf(full, sizeof(full), "%s/%s", AROMA_TMP, fn);
    FILE * pf = fopen(full, "rb");
    if (!pf) continue;

    char line[512];
    while (fgets(line, sizeof(line), pf) != NULL) {
      char * nl = strpbrk(line, "\r\n");
      if (nl) *nl = '\0';
      if (line[0] == '\0' || line[0] == '#') continue;
      char * eq = strchr(line, '=');
      if (!eq) continue;
      *eq = '\0';
      if (ani_is_secret_key(line)) continue;
      fprintf(out, "%s:%s=%s\n", fn, line, eq + 1);
      count++;
    }
    fclose(pf);
  }
  fclose(out);
  closedir(d);
  chmod(path, 0644);

  if (saved_path && saved_sz > 0) {
    snprintf(saved_path, saved_sz, "%s", path);
  }
  return count;
}

int ani_preset_load(const char * name, char * loaded_path, size_t loaded_sz) {
  char path[420];
  if (!ani_preset_resolve_path(name, path, sizeof(path), 0)) {
    return -1;
  }

  FILE * fp = fopen(path, "rb");
  if (!fp) return -1;

  int count = 0;
  char line[512];
  while (fgets(line, sizeof(line), fp) != NULL) {
    char * nl = strpbrk(line, "\r\n");
    if (nl) *nl = '\0';
    if (line[0] == '\0' || line[0] == '#') continue;
    char * eq = strchr(line, '=');
    if (!eq) continue;
    *eq = '\0';
    const char * val = eq + 1;
    char * colon = strchr(line, ':');
    if (!colon) continue;
    *colon = '\0';
    const char * pfile = line;
    const char * key   = colon + 1;
    if (pfile[0] == '\0' || key[0] == '\0') continue;
    if (strchr(pfile, '/') != NULL || strstr(pfile, "..") != NULL) continue;
    if (ani_is_internal_or_secret_prop(pfile) || ani_is_secret_key(key)) continue;

    char dst[384];
    snprintf(dst, sizeof(dst), "%s/%s", AROMA_TMP, pfile);
    aui_set_prop_key(dst, key, val);
    count++;
  }
  fclose(fp);

  if (loaded_path && loaded_sz > 0) {
    snprintf(loaded_path, loaded_sz, "%s", path);
  }
  return count;
}
