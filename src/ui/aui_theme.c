/*
 * Copyright (C) 2011 Ahmad Amarullah ( http://amarullz.com/ )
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
 * Descriptions:
 * -------------
 * Source code for parsing and processing edify script (aroma-config)
 *
 */

#include "aui_internal.h"


//*
//* GLOBAL UI VARIABLES
//*
int     aparse_installpos = 0;  //-- Is already run install function
int     aparse_backpos    = 0;  //-- Back Position in edify
int     aparse_startpos   = 0;  //-- Start Position of current expression
byte    aparse_isback     = 0;  //-- Is NULL return was Back Message
byte    aui_isbgredraw    = 0;  //-- Is Background Need Redrawed
int     aui_minY          = 0;  //-- Most Top Allowable UI Draw Position (Y)
CANVAS  aui_bg;                 //-- Saved CANVAS for background
CANVAS  aui_win_bg;             //-- Current drawed CANVAS for windows background
byte     transition_style  = 8; /* Default: Fade */
byte     aroma_has_user_transition = 0;

byte aui_map_transition(byte base_dir) {
  if (transition_style == 12) {
    return 4; /* None / Instant */
  }
  if (base_dir == 2 || base_dir == 3) {
    if (transition_style == 4)  return (base_dir == 2) ? 6 : 7; /* Stack */
    if (transition_style == 8)  return 0;                       /* Fade */
    if (transition_style == 10) return (base_dir == 2) ? 8 : 9; /* Zoom */
    return base_dir;                                            /* Slide */
  }
  return base_dir;
}

const char * aui_get_user_transition(void) {
  if (transition_style == 4)  return "stack";
  if (transition_style == 8)  return "fade";
  if (transition_style == 10) return "zoom";
  if (transition_style == 12) return "none";
  return "slide";
}

void aui_set_user_transition_nosave(const char * style) {
  if (style == NULL) return;
  aroma_has_user_transition = 1;
  if (strcmp(style, "stack") == 0)      transition_style = 4;
  else if (strcmp(style, "fade") == 0)  transition_style = 8;
  else if (strcmp(style, "zoom") == 0)  transition_style = 10;
  else if (strcmp(style, "none") == 0)  transition_style = 12;
  else                                  transition_style = 0;
}

void aui_set_user_transition(const char * style) {
  aui_set_user_transition_nosave(style);
  ani_settings_save();
}
PNGCANVAS * pico_back = NULL;
PNGCANVAS * pico_next = NULL;
PNGCANVAS * pico_menu = NULL;
void aui_release_cached_icons() {
  if (pico_back != NULL) {
    apng_close(pico_back);
    free(pico_back);
  }
  
  if (pico_next != NULL) {
    apng_close(pico_next);
    free(pico_next);
  }
  
  if (pico_menu != NULL) {
    apng_close(pico_menu);
    free(pico_menu);
  }
}
PNGCANVAS * aui_back_icon() {
  if (aui_isbgredraw) {
    if (pico_back != NULL) {
      apng_close(pico_back);
      free(pico_back);
    }
    
    pico_back = (PNGCANVAS *) malloc(sizeof(PNGCANVAS));
    
    if (strcmp(acfg()->icon_back, "") == 0) {
      snprintf(acfg()->icon_back, 128, "%s", "@back");
    }
    
    if (!apng_load(pico_back, acfg()->icon_back)) {
      if (!apng_load(pico_back, "@back")) {
        free(pico_back);
        pico_back = NULL;
      }
    }
  }
  
  return pico_back;
}
PNGCANVAS * aui_next_icon() {
  if (aui_isbgredraw) {
    if (pico_next != NULL) {
      apng_close(pico_next);
      free(pico_next);
    }
    
    pico_next = (PNGCANVAS *) malloc(sizeof(PNGCANVAS));
    
    if (strcmp(acfg()->icon_next, "") == 0) {
      snprintf(acfg()->icon_next, 128, "%s", "@next");
    }
    
    if (!apng_load(pico_next, acfg()->icon_next)) {
      if (!apng_load(pico_next, "@next")) {
        free(pico_next);
        pico_next = NULL;
      }
    }
  }
  
  return pico_next;
}
PNGCANVAS * aui_menu_icon() {
  if (aui_isbgredraw) {
    if (pico_menu != NULL) {
      apng_close(pico_menu);
      free(pico_menu);
    }
    
    pico_menu = (PNGCANVAS *) malloc(sizeof(PNGCANVAS));
    
    if (!apng_load(pico_menu, "@menu")) {
      free(pico_menu);
      pico_menu = NULL;
    }
  }
  
  return pico_menu;
}

//-- Back History
int     aparse_history[APARSE_MAXHISTORY];
int     aparse_history_pos = 0;
int     aparse_current_position = 0;
byte    aparse_is_back_request = 0;
int     aparse_last_back_view = 0;
//*
//* MACROS
//*

/************************************[ AROMA INSTALLER UI - LIBRARIES ]************************************/
typedef struct {
  char fonts[256];
  int  size;
  byte res;
  int  dp;
  int  font_scale;
} AFONTUI, * AFONTUIP;
byte af_request_font     = 0;
static AFONTUI af_loaded_big    = {0};
static AFONTUI af_loaded_small  = {0};
static AFONTUI af_req_big       = {0};
static AFONTUI af_req_small     = {0};
void request_font_change(byte big, int size, char * fonts, byte isresload) {
  AFONTUIP f = (big) ? &af_req_big : &af_req_small;
  f->size = size;
  f->res = isresload;
  snprintf(f->fonts, 256, "%s", fonts);
  af_request_font = 1;
}
void aui_request_font_refresh(void) {
  if (af_req_small.fonts[0] != '\0' || af_req_big.fonts[0] != '\0') {
    af_request_font = 1;
  }
  aui_isbgredraw = 1;
}
void apply_font_change_request(byte big) {
  AFONTUIP f = (big) ? &af_req_big : &af_req_small;
  AFONTUIP g = (big) ? &af_loaded_big : &af_loaded_small;
  int cur_dp = agdp();
  int cur_fscale = ani_settings_get_font_scale();
  if (f->fonts[0] == '\0') {
    return;
  }
  byte ischange = ((f->size != g->size) || (f->res != g->res) || (cur_dp != g->dp) || (cur_fscale != g->font_scale));
  
  if (!ischange) {
    ischange = (strcmp(f->fonts, g->fonts) != 0);
  }
  
  if (ischange) {
    /* Copy */
    memcpy(g, f, sizeof(AFONTUI));
    g->dp = cur_dp;
    g->font_scale = cur_fscale;
    char zpath[256];
    
    if (g->res) {
      snprintf(zpath, 256, "%s/", AROMA_DIR);
    }
    else {
      snprintf(zpath, 256, "%s", "");
    }
    
    if (!big) {
      if (!ag_loadsmallfont(g->fonts, g->size, zpath)) {
        ag_loadsmallfont("fonts/small", 0, NULL);
      }
    }
    else {
      if (!ag_loadbigfont(g->fonts, g->size, zpath)) {
        ag_loadbigfont("fonts/big", 0, NULL);
      }
    }
  }
}
void aui_setthemeconfig(char * prop, char * key, byte * b);
void aui_setthemecolor(char * prop, char * key, color * cl);
char aroma_theme_request[64] = {0};
byte aroma_theme_new_request = 1;
char aroma_user_theme[64] = {0};
byte aroma_has_user_theme = 0;
char aroma_user_accent[32] = "default";
byte aroma_has_user_accent = 0;
byte aroma_accent_dirty = 0;
char aroma_user_font[64] = "googlesans";
char aroma_user_font_file[96] = "GoogleSans-Regular.ttf";
byte aroma_has_user_font = 0;

const char * aui_get_user_accent(void) {
  return aroma_user_accent;
}

static void aui_apply_accent_colors(void) {
  if (strcmp(aroma_user_accent, "default") == 0 || aroma_user_accent[0] == '\0') {
    return;
  }

  color c1 = 0, c2 = 0, cfg_fg = AG_COLOR_WHITE, glow = 0;
  byte matched = 1;

  if (strcmp(aroma_user_accent, "blue") == 0) {
    c1 = strtocolor("#3B82F6"); c2 = strtocolor("#2563EB"); glow = strtocolor("#60A5FA"); cfg_fg = strtocolor("#FFFFFF");
  }
  else if (strcmp(aroma_user_accent, "mono") == 0) {
    c1 = strtocolor("#EAEAEA"); c2 = strtocolor("#CFCFCF"); glow = strtocolor("#FFFFFF"); cfg_fg = strtocolor("#000000");
  }
  else if (strcmp(aroma_user_accent, "emerald") == 0) {
    c1 = strtocolor("#10B981"); c2 = strtocolor("#059669"); glow = strtocolor("#34D399"); cfg_fg = strtocolor("#FFFFFF");
  }
  else if (strcmp(aroma_user_accent, "crimson") == 0) {
    c1 = strtocolor("#EF4444"); c2 = strtocolor("#DC2626"); glow = strtocolor("#F87171"); cfg_fg = strtocolor("#FFFFFF");
  }
  else if (strcmp(aroma_user_accent, "amber") == 0) {
    c1 = strtocolor("#F59E0B"); c2 = strtocolor("#D97706"); glow = strtocolor("#FBBF24"); cfg_fg = strtocolor("#000000");
  }
  else if (strcmp(aroma_user_accent, "violet") == 0) {
    c1 = strtocolor("#8B5CF6"); c2 = strtocolor("#7C3AED"); glow = strtocolor("#A78BFA"); cfg_fg = strtocolor("#FFFFFF");
  }
  else if (strcmp(aroma_user_accent, "cyan") == 0) {
    c1 = strtocolor("#06B6D4"); c2 = strtocolor("#0891B2"); glow = strtocolor("#22D3EE"); cfg_fg = strtocolor("#000000");
  }
  else if (aroma_user_accent[0] == '#' && (strlen(aroma_user_accent) == 4 || strlen(aroma_user_accent) == 7)) {
    c1 = strtocolor(aroma_user_accent);
    c2 = ag_calpushad(c1);
    glow = ag_calculatealpha(c1, AG_COLOR_WHITE, 75);
    int lum = (ag_r(c1) * 299 + ag_g(c1) * 587 + ag_b(c1) * 114) / 1000;
    cfg_fg = (lum > 155) ? strtocolor("#000000") : strtocolor("#FFFFFF");
  }
  else {
    matched = 0;
  }

  if (!matched) {
    return;
  }

  /* Release legacy selection/progress PNGs so live accent color shines through on every theme */
  atheme_release("img.selection");
  atheme_release("img.selection.push");
  atheme_release("img.prograss.fill");

  acfg()->selectbg     = c1;
  acfg()->selectbg_g   = c2;
  acfg()->selectfg     = cfg_fg;
  acfg()->progressglow = glow;
  acfg()->scrollbar    = c1;
}

void aui_set_user_accent_nosave(const char * id) {
  aroma_has_user_accent = 1;
  snprintf(aroma_user_accent, sizeof(aroma_user_accent), "%s", (id && id[0]) ? id : "default");
  aroma_accent_dirty = 1;
  aroma_theme_new_request = 1;
  aui_isbgredraw = 1;
}

void aui_set_user_accent(const char * id) {
  aui_set_user_accent_nosave(id);
  ani_settings_save();
}

void aui_get_slot_suffix(char * out, size_t out_sz) {
  if (!out || out_sz == 0) return;
  out[0] = '\0';
  /* 1. Classic /proc/cmdline */
  FILE * fp = fopen("/proc/cmdline", "r");
  if (fp) {
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    const char * p = strstr(buf, "androidboot.slot_suffix=");
    if (p) {
      p += 24;
      size_t i = 0;
      while (p[i] && p[i] != ' ' && p[i] != '\n' && p[i] != '\r' && i + 1 < out_sz) {
        out[i] = p[i];
        i++;
      }
      out[i] = '\0';
      if (out[0]) return;
    }
  }
  /* 2. Modern Android 12-16+ /proc/bootconfig (e.g. Pixel / Tensor / GKI 2.0) */
  fp = fopen("/proc/bootconfig", "r");
  if (fp) {
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    const char * p = strstr(buf, "androidboot.slot_suffix");
    if (p) {
      const char * eq = strchr(p, '=');
      if (eq) {
        eq++;
        while (*eq == ' ' || *eq == '\t' || *eq == '"') eq++;
        size_t i = 0;
        while (eq[i] && eq[i] != '"' && eq[i] != '\n' && eq[i] != '\r' && eq[i] != ' ' && i + 1 < out_sz) {
          out[i] = eq[i];
          i++;
        }
        out[i] = '\0';
      }
    }
  }
}

int aui_statusbar_height(void) {
  int fh = ag_fontheight(0);
  if (fh <= 0) fh = agdp() * 12;
  return fh + (agdp() * 4);
}

void aui_draw_statusbar(CANVAS * cv, int sbH) {
  if (!cv || sbH <= 0) return;

  /* Background matches titlebar seamlessly */
  color sbg = acfg()->titlebg;
  ag_rect(cv, 0, 0, agw(), sbH, sbg);

  /* Clock (left of center punch-hole camera) */
  char timebuf[24] = "";
  time_t now = time(NULL);
  struct tm lt;
  struct tm * tptr = NULL;
  if (ag_android_has_tz()) {
    time_t adj = now + ((time_t) ag_android_tz_offset_min() * 60);
    tptr = gmtime_r(&adj, &lt);
  }
  else {
    tptr = localtime_r(&now, &lt);
  }
  if (tptr != NULL) {
    snprintf(timebuf, sizeof(timebuf), "%02d:%02d", lt.tm_hour, lt.tm_min);
  }

  /* Battery capacity & charging state */
  int bat = -1;
  byte chg = 0;
  FILE * fp = fopen("/sys/class/power_supply/battery/capacity", "r");
  if (!fp) fp = fopen("/sys/class/power_supply/bms/capacity", "r");
  if (fp) {
    if (fscanf(fp, "%d", &bat) != 1) bat = -1;
    fclose(fp);
  }
  fp = fopen("/sys/class/power_supply/battery/status", "r");
  if (fp) {
    char st[32] = {0};
    if (fgets(st, sizeof(st), fp)) {
      if (strncmp(st, "Charging", 8) == 0) chg = 1;
    }
    fclose(fp);
  }

  /* Active A/B slot */
  char slot[16] = {0};
  aui_get_slot_suffix(slot, sizeof(slot));
  const char * slot_lbl = NULL;
  if (strcmp(slot, "_a") == 0) slot_lbl = "Slot A";
  else if (strcmp(slot, "_b") == 0) slot_lbl = "Slot B";

  char rightbuf[64] = "";
  if (slot_lbl && bat >= 0) {
    snprintf(rightbuf, sizeof(rightbuf), "%s  •  %d%%%s", slot_lbl, bat, chg ? "+" : "");
  }
  else if (bat >= 0) {
    snprintf(rightbuf, sizeof(rightbuf), "%d%%%s", bat, chg ? "+" : "");
  }
  else if (slot_lbl) {
    snprintf(rightbuf, sizeof(rightbuf), "%s", slot_lbl);
  }

  int margin = agdp() * 5;
  int ty = (sbH - ag_fontheight(0)) / 2;
  if (ty < 0) ty = 0;
  color fg = ag_calculatealpha(acfg()->titlebg, acfg()->titlefg, 210);

  if (timebuf[0]) {
    int tw = ag_txtwidth(timebuf, 0);
    ag_text(cv, tw, margin, ty, timebuf, fg, 0);
  }
  if (rightbuf[0]) {
    int rw = ag_txtwidth(rightbuf, 0);
    ag_text(cv, rw, agw() - margin - rw, ty, rightbuf, fg, 0);
  }
}

/* Update or append a single key=val line in a .prop file while preserving other keys */
void aui_set_prop_key(const char * path, const char * key, const char * val) {
  if (!path || !key || !val) return;
  char * existing = aui_readfromfs((char *) path);
  FILE * fp = fopen(path, "wb");
  if (!fp) {
    if (existing) free(existing);
    return;
  }
  byte replaced = 0;
  size_t klen = strlen(key);
  if (existing) {
    char * p = existing;
    while (*p) {
      char * nl = strchr(p, '\n');
      size_t len = nl ? (size_t)(nl - p) : strlen(p);
      while (len > 0 && p[len - 1] == '\r') len--;
      if (len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
        if (!replaced) {
          fprintf(fp, "%s=%s\n", key, val);
          replaced = 1;
        }
      }
      else if (len > 0) {
        fwrite(p, 1, len, fp);
        fputc('\n', fp);
      }
      if (!nl) break;
      p = nl + 1;
    }
    free(existing);
  }
  if (!replaced) {
    fprintf(fp, "%s=%s\n", key, val);
  }
  fclose(fp);
}

byte aui_font_exists(const char * ttf_file) {
  if (ttf_file == NULL || ttf_file[0] == '\0') {
    return 0;
  }
  char fpath[256];
  AZMEM mem;
  snprintf(fpath, sizeof(fpath), "%s/ttf/%s", AROMA_DIR, ttf_file);
  if (az_readmem(&mem, fpath, 0)) {
    free(mem.data);
    return 1;
  }
  return 0;
}

const char * aui_get_user_font(void) {
  return aroma_user_font;
}

void aui_detect_font_id(const char * spec) {
  if (spec == NULL || spec[0] == '\0') return;
  if (strstr(spec, "GoogleSans") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "googlesans");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "GoogleSans-Regular.ttf");
  }
  else if (strstr(spec, "Inter") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "inter");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "Inter-Regular.ttf");
  }
  else if (strstr(spec, "PlusJakartaSans") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "plusjakartasans");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "PlusJakartaSans-Regular.ttf");
  }
  else if (strstr(spec, "Outfit") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "outfit");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "Outfit-Regular.ttf");
  }
  else if (strstr(spec, "Ubuntu") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "ubuntu");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "Ubuntu-Regular.ttf");
  }
  else if (strstr(spec, "JetBrainsMono") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "jetbrainsmono");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "JetBrainsMono-Regular.ttf");
  }
  else if (strstr(spec, "Roboto") != NULL) {
    snprintf(aroma_user_font, sizeof(aroma_user_font), "roboto");
    snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "Roboto-Regular.ttf");
  }
}

void aui_set_user_font_nosave(const char * id, const char * ttf_file) {
  if (id == NULL || ttf_file == NULL || ttf_file[0] == '\0') {
    return;
  }
  aroma_has_user_font = 1;
  snprintf(aroma_user_font, sizeof(aroma_user_font), "%s", id);
  snprintf(aroma_user_font_file, sizeof(aroma_user_font_file), "%s", ttf_file);
  char spec[256];
  snprintf(spec, sizeof(spec), "ttf/%s;ttf/DroidSansFallback.ttf;", ttf_file);
  int sm_sz = (af_req_small.size > 0) ? af_req_small.size : 12;
  int bg_sz = (af_req_big.size > 0) ? af_req_big.size : 14;
  request_font_change(0, sm_sz, spec, 1);
  request_font_change(1, bg_sz, spec, 1);
  aui_isbgredraw = 1;
}

void aui_set_user_font(const char * id, const char * ttf_file) {
  aui_set_user_font_nosave(id, ttf_file);
  ani_settings_save();
}

byte aroma_theme_update();

void aui_sync_theme_and_font(void) {
  static int last_icon_dp = 0;
  byte theme_changed = 0;
  if (aroma_theme_new_request) {
    aroma_theme_update();
    theme_changed = 1;
  }
  if (af_request_font) {
    apply_font_change_request(0);
    apply_font_change_request(1);
    af_request_font = 0;
  }
  if (theme_changed || last_icon_dp != agdp() || pico_menu == NULL || pico_back == NULL || pico_next == NULL) {
    byte prev = aui_isbgredraw;
    aui_isbgredraw = 1;
    aui_back_icon();
    aui_next_icon();
    aui_menu_icon();
    aui_isbgredraw = prev;
    last_icon_dp = agdp();
  }
}

byte aui_theme_exists(const char * id) {
  if (id == NULL || id[0] == '\0' || strcmp(id, "generic") == 0) {
    return 1;
  }
  char prop_path[256];
  AZMEM mem;
  snprintf(prop_path, sizeof(prop_path), "%s/themes/%s/theme.prop", AROMA_DIR, id);
  if (az_readmem(&mem, prop_path, 0)) {
    free(mem.data);
    return 1;
  }
  return 0;
}

void aui_set_user_theme_nosave(const char * id) {
  aroma_has_user_theme = 1;
  snprintf(aroma_user_theme, sizeof(aroma_user_theme), "%s", (id != NULL) ? id : "");
  snprintf(aroma_theme_request, sizeof(aroma_theme_request), "%s", aroma_user_theme);
  /* Reset live accent override when switching to a classic theme so its authentic 9-patch & palette stay 100% intact */
  if (strcmp(aroma_user_theme, "amoled") != 0) {
    snprintf(aroma_user_accent, sizeof(aroma_user_accent), "default");
    aroma_accent_dirty = 1;
  }
  aroma_theme_new_request = 1;
  aui_isbgredraw = 1;
}

void aui_set_user_theme(const char * id) {
  aui_set_user_theme_nosave(id);
  ani_settings_save();
}
byte aroma_theme_update() {
  //-- Parse The Prop
  char themename[256];
  snprintf(themename, 256, "%s/themes/%s/theme.prop", AROMA_DIR, aroma_theme_request);
  
  if (!aroma_accent_dirty && strcmp(aroma_theme_request, acfg()->themename) == 0) {
    /* Not Changed */
    aroma_theme_new_request = 0;
    return 0;
  }
  
  /* Reset Request */
  aroma_theme_new_request = 0;
  aroma_accent_dirty = 0;
  /* Reset Theme */
  acfg_init_ex(1);
  
  /* Return If Generic */
  if ((strcmp(aroma_theme_request, "") == 0) || (strcmp(aroma_theme_request, "generic") == 0)) {
    snprintf(acfg()->themename, 64, "");
    aui_apply_accent_colors();
    return 1;
  }
  
  /* Read Theme Prop */
  char * propstr = aui_readfromzip(themename);
  
  if (propstr) {
    int i = 0;
    
    for (i = 0; i < AROMA_THEME_CNT; i++) {
      char * key = atheme_key(i);
      char * val = aui_parsepropstring(propstr, key);
      
      if (val != NULL) {
        if (strcmp(val, "") != 0) {
          snprintf(themename, 256, "themes/%s/%s", aroma_theme_request, val);
          atheme_create(key, themename);
        }
        
        free(val);
      }
    }
    
    aui_setthemecolor(propstr,  "color.winbg",              &acfg()->winbg);
    aui_setthemecolor(propstr,  "color.winbg_g",            &acfg()->winbg_g);
    aui_setthemecolor(propstr,  "color.winfg",              &acfg()->winfg);
    aui_setthemecolor(propstr,  "color.winfg_gray",         &acfg()->winfg_gray);
    aui_setthemecolor(propstr,  "color.dialogbg",           &acfg()->dialogbg);
    aui_setthemecolor(propstr,  "color.dialogbg_g",         &acfg()->dialogbg_g);
    aui_setthemecolor(propstr,  "color.dialogfg",           &acfg()->dialogfg);
    aui_setthemecolor(propstr,  "color.textbg",             &acfg()->textbg);
    aui_setthemecolor(propstr,  "color.textfg",             &acfg()->textfg);
    aui_setthemecolor(propstr,  "color.textfg_gray",        &acfg()->textfg_gray);
    aui_setthemecolor(propstr,  "color.controlbg",          &acfg()->controlbg);
    aui_setthemecolor(propstr,  "color.controlbg_g",        &acfg()->controlbg_g);
    aui_setthemecolor(propstr,  "color.controlfg",          &acfg()->controlfg);
    aui_setthemecolor(propstr,  "color.selectbg",           &acfg()->selectbg);
    aui_setthemecolor(propstr,  "color.selectbg_g",         &acfg()->selectbg_g);
    aui_setthemecolor(propstr,  "color.selectfg",           &acfg()->selectfg);
    aui_setthemecolor(propstr,  "color.titlebg",            &acfg()->titlebg);
    aui_setthemecolor(propstr,  "color.titlebg_g",          &acfg()->titlebg_g);
    aui_setthemecolor(propstr,  "color.titlefg",            &acfg()->titlefg);
    aui_setthemecolor(propstr,  "color.dlgtitlebg",         &acfg()->dlgtitlebg);
    aui_setthemecolor(propstr,  "color.dlgtitlebg_g",       &acfg()->dlgtitlebg_g);
    aui_setthemecolor(propstr,  "color.dlgtitlefg",         &acfg()->dlgtitlefg);
    aui_setthemecolor(propstr,  "color.scrollbar",          &acfg()->scrollbar);
    aui_setthemecolor(propstr,  "color.navbg",              &acfg()->navbg);
    aui_setthemecolor(propstr,  "color.navbg_g",            &acfg()->navbg_g);
    aui_setthemecolor(propstr,  "color.border",             &acfg()->border);
    aui_setthemecolor(propstr,  "color.border_g",           &acfg()->border_g);
    aui_setthemecolor(propstr,  "color.progressglow",       &acfg()->progressglow);
    aui_setthemeconfig(propstr, "config.roundsize",         &acfg()->roundsz);
    aui_setthemeconfig(propstr, "config.button_roundsize",  &acfg()->btnroundsz);
    aui_setthemeconfig(propstr, "config.window_roundsize",  &acfg()->winroundsz);
    aui_setthemeconfig(propstr, "config.transition_frame",  &acfg()->fadeframes);
    free(propstr);
    snprintf(acfg()->themename, 64, "%s", aroma_theme_request);
  }
  else {
    snprintf(acfg()->themename, 64, "");
  }

  aui_apply_accent_colors();
  return 1;
}
//*
//* Redraw Window Background
//*
void aui_redraw() {
  if (aui_bg.w != agw() || aui_bg.h != agh()) {
    ag_ccanvas(&aui_bg);
    ag_ccanvas(&aui_win_bg);
    ag_canvas(&aui_bg, agw(), agh());
    ag_canvas(&aui_win_bg, agw(), agh());
    aui_isbgredraw = 1;
  }
  if (!aui_isbgredraw) {
    return;
  }
  
  if (aroma_theme_new_request) {
    aroma_theme_update();
  }
  
  if (af_request_font) {
    apply_font_change_request(0);
    apply_font_change_request(1);
    af_request_font = 0;
  }
  
  aui_back_icon();
  aui_next_icon();
  aui_menu_icon();
  ag_blank(&aui_bg);
  int sbH   = aui_statusbar_height();
  int elmP  = agdp() * 2;
  int capH  = ag_fontheight(1) + (elmP * 2);
  aui_minY  = sbH + capH;
  ag_rect(&aui_bg, 0, 0, agw(), agh(), AG_COLOR_BLACK);
  
  //-- Background
  if (!atheme_id_draw(0, &aui_bg, 0, 0, agw(), agh())) {
    ag_roundgrad(&aui_bg, 0, 0, agw(), agh(), acfg()->winbg, acfg()->winbg_g, acfg()->winroundsz * agdp() + 2);
  }

  //-- Slim Top Status Bar (Clock | Punch-hole Safe Gap | Slot + Battery)
  aui_draw_statusbar(&aui_bg, sbH);
  
  //-- Titlebar directly below status bar
  if (!atheme_id_draw(1, &aui_bg, 0, sbH, agw(), capH)) {
    ag_roundgrad_ex(&aui_bg, 0, sbH, agw(), capH, acfg()->titlebg, acfg()->titlebg_g, 0, 0, 0, 0, 0);
  }
  /* Subtle hairline divider under titlebar for modern AMOLED Material 3 separation */
  if (aui_is_m3()) {
    ag_rect(&aui_bg, 0, sbH + capH - 1, agw(), 1, ag_calculatealpha(acfg()->titlebg, acfg()->border, 120));
  }
  
  aui_isbgredraw = 0;
}

//*
//* Init Window Background With New Title
//*
void aui_setbg(char * titlev) {
  char title[64];
  snprintf(title, 64, "%s", titlev);
  aui_redraw();
  int sbH   = aui_statusbar_height();
  int elmP  = agdp() * 2;
  int titW  = ag_txtwidth(title, 1);
  ag_draw(&aui_win_bg, &aui_bg, 0, 0);
  /* Refresh live clock & battery on every screen transition */
  aui_draw_statusbar(&aui_win_bg, sbH);
  ag_textf(&aui_win_bg, titW + (agdp() * 2), ((agw() / 2) - (titW / 2)) + 1, sbH + elmP + 1, title, acfg()->titlebg_g, 1);
  ag_text(&aui_win_bg, titW + (agdp() * 2), (agw() / 2) - (titW / 2), sbH + elmP, title, acfg()->titlefg, 1);
}

//*
//* Draw Navigation Bar
//*
void aui_drawnav(CANVAS * bg, int x, int y, int w, int h) {
  if (!atheme_id_draw(2, bg, x, y, w, h)) {
    ag_roundgrad_ex(
      bg, x, y, w, h,
      acfg()->navbg,
      acfg()->navbg_g,
      (acfg()->winroundsz * agdp()) - 2, 0, 0, 1, 1
    );
  }
}

void aui_calc_nav_geom(int nav_h, int * left_x, int * btn_w) {
  /* Align bottom bar with page card edges */
  int nPad = agdp() * 2;
  int span = agw() - (nPad * 2);
  int bw = (span - nav_h) / 2;
  if (bw < 0) bw = 0;
  int total = (bw * 2) + nav_h;
  *left_x = (agw() - total) / 2;
  *btn_w  = bw;
}

//*
//* Read Strings From filesystem
//*

void aui_ensure_ready(void) {
  if (aui_isbgredraw || aroma_theme_new_request || af_request_font) {
    aui_redraw();
  }
}
