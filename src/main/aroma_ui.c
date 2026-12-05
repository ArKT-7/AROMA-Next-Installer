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

#include <dirent.h>         //-- Directory Traversal for summary()
#include <fcntl.h>          //-- O_RDONLY/O_WRONLY for handover_to_recovery()
#include <sys/stat.h>       //-- Filesystem Stats
#include <time.h>           //-- Clock for Top Status Bar
#include "../edify/expr.h"  //-- Edify Parser
#include "../aroma.h"

#define APARSE_MAXHISTORY 256

//*
//* GLOBAL UI VARIABLES
//*
static  int     aparse_installpos = 0;  //-- Is already run install function
static  int     aparse_backpos    = 0;  //-- Back Position in edify
static  int     aparse_startpos   = 0;  //-- Start Position of current expression
static  byte    aparse_isback     = 0;  //-- Is NULL return was Back Message
static  byte    aui_isbgredraw    = 0;  //-- Is Background Need Redrawed
static  int     aui_minY          = 0;  //-- Most Top Allowable UI Draw Position (Y)
static  CANVAS  aui_bg;                 //-- Saved CANVAS for background
static  CANVAS  aui_win_bg;             //-- Current drawed CANVAS for windows background
static byte     transition_style  = 8; /* Default: Fade */
static byte     aroma_has_user_transition = 0;

static byte aui_map_transition(byte base_dir) {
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
static  int     aparse_history[APARSE_MAXHISTORY];
static  int     aparse_history_pos = 0;
static  int     aparse_current_position = 0;
static  byte    aparse_is_back_request = 0;
static  int     aparse_last_back_view = 0;
//*
//* MACROS
//*
#define _INITBACK() \
  int func_pos = ++aparse_current_position; \
  if (aparse_history_pos<APARSE_MAXHISTORY) { \
    aparse_history[aparse_history_pos++]=func_pos; \
  } \
  if ((func_pos<aparse_installpos)||(func_pos<aparse_startpos)){ \
    aparse_backpos = func_pos; \
    return StringValue(strdup("")); \
  } \
  byte is_back_request  = (aparse_last_back_view==func_pos)?4:aparse_is_back_request+2; \
  if (aparse_last_back_view==0) { if (!aparse_is_back_request) { is_back_request = 5; }} \
  aparse_last_back_view = func_pos; \
  aparse_is_back_request = 0; \
  is_back_request = aui_map_transition(is_back_request);

#define _FINISHBACK() \
  if (func_pos==-4){ \
    return NULL; \
  } \
  aparse_backpos = func_pos;

#define _INITARGS() \
  char** args = ReadVarArgs(state, argc, argv); \
  if (args==NULL) return NULL;

#define _FREEARGS() \
  int freearg_i; \
  for (freearg_i=0;freearg_i<argc;++freearg_i) free(args[freearg_i]); \
  free(args);

#define MAX_FILE_GETPROP_SIZE    65536

/************************************[ AROMA INSTALLER UI - LIBRARIES ]************************************/
typedef struct {
  char fonts[256];
  int  size;
  byte res;
  int  dp;
  int  font_scale;
} AFONTUI, * AFONTUIP;
static byte af_request_font     = 0;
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
static char aroma_user_theme[64] = {0};
static byte aroma_has_user_theme = 0;
static char aroma_user_accent[32] = "default";
static byte aroma_has_user_accent = 0;
static byte aroma_accent_dirty = 0;
static char aroma_user_font[64] = "googlesans";
static char aroma_user_font_file[96] = "GoogleSans-Regular.ttf";
static byte aroma_has_user_font = 0;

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

static void aui_detect_font_id(const char * spec) {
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
char * aui_readfromfs(char * name) {
  char * buffer = NULL;
  struct stat st;
  
  if (stat(name, &st) < 0) {
    return NULL;
  }
  
  if (st.st_size > MAX_FILE_GETPROP_SIZE) {
    return NULL;
  }
  
  buffer = malloc(st.st_size + 1);
  
  if (buffer == NULL) {
    goto done;
  }
  
  FILE * f = fopen(name, "rb");
  
  if (f == NULL) {
    goto done;
  }
  
  if (fread(buffer, 1, st.st_size, f) != st.st_size) {
    fclose(f);
    goto done;
  }
  
  buffer[st.st_size] = '\0';
  fclose(f);
  return buffer;
done:
  free(buffer);
  return NULL;
}

//*
//* Write Strings into file
//*
void aui_writetofs(char * name, char * value) {
  FILE * fp = fopen(name, "wb");
  
  if (fp != NULL) {
    fwrite(value, 1, strlen(value), fp);
    fclose(fp);
  }
}

//*
//* Read Strings From Temporary File
//*
char * aui_readfromtmp(char * name) {
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, name);
  return aui_readfromfs(path);
}

//*
//* Write Strings From Temporary File
//*
void aui_writetotmp(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, name);
  aui_writetofs(path, value);
}

//*
//* Read Strings From ZIP
//*
char * aui_readfromzip(char * name) {
  AZMEM filedata;
  
  if (!az_readmem(&filedata, name, 0)) {
    return NULL;
  }
  
  return filedata.data;
}

//*
//* Parse PROP String
//*
char * aui_parsepropstring(char * bf, char * key) {
  char * result = NULL;
  
  if (bf == NULL) {
    return result;
  }
  
  char * buffer = strdup(bf);
  char * line = strtok(buffer, "\n");
  
  do {
    while (*line && isspace(*line)) {
      ++line;
    }
    
    if (*line == '\0' || *line == '#') {
      continue;
    }
    
    char * equal = strchr(line, '=');
    
    if (equal == NULL) {
      goto done;
    }
    
    char * key_end = equal - 1;
    
    while (key_end > line && isspace(*key_end)) {
      --key_end;
    }
    
    key_end[1] = '\0';
    
    if (strcmp(key, line) != 0) {
      continue;
    }
    
    char * val_start = equal + 1;
    
    while (*val_start && isspace(*val_start)) {
      ++val_start;
    }
    
    char * val_end = val_start + strlen(val_start) - 1;
    
    while (val_end > val_start && isspace(*val_end)) {
      --val_end;
    }
    
    val_end[1] = '\0';
    result = strdup(val_start);
    break;
  }
  while ((line = strtok(NULL, "\n")));
  
  free(buffer);
done:
  return result;
}

//*
//* Parse PROP Files
//*
char * aui_parseprop(char * filename, char * key) {
  char * buffer = aui_readfromfs(filename);
  char * result = aui_parsepropstring(buffer, key);
  free(buffer);
  return result;
}

//*
//* Parse PROP from ZIP
//*
char * aui_parsepropzip(char * filename, char * key) {
  char * buffer = aui_readfromzip(filename);
  char * result = aui_parsepropstring(buffer, key);
  free(buffer);
  return result;
}

//*
//* Read Variable
//*
char * aui_getvar(char * name) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  return aui_readfromfs(path);
}

//*
//* Set Variable
//*
void aui_setvar(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  aui_writetofs(path, value);
}

//*
//* Append Variable
//*
void aui_appendvar(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  FILE * fp = fopen(path, "ab");
  
  if (fp != NULL) {
    fwrite(value, 1, strlen(value), fp);
    fclose(fp);
  }
}

//*
//* Delete Variable
//*
void aui_delvar(char * name) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  unlink(path);
}

//*
//* Prepend Variable
//*
void aui_prependvar(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  char * buf = aui_getvar(name);
  FILE * fp = fopen(path, "wb");
  
  if (fp != NULL) {
    fwrite(value, 1, strlen(value), fp);
    
    if (buf != NULL) {
      fwrite(buf, 1, strlen(buf), fp);
    }
    
    fclose(fp);
  }
  
  if (buf != NULL) {
    free(buf);
  }
}

//*
//* Set Colorset From Prop String
//*
void aui_setthemecolor(char * prop, char * key, color * cl) {
  char * val = aui_parsepropstring(prop, key);
  
  if (val != NULL) {
    cl[0] = strtocolor(val);
    free(val);
  }
}
//*
//* Set Drawing Config From Prop String
//*
void aui_setthemeconfig(char * prop, char * key, byte * b) {
  char * val = aui_parsepropstring(prop, key);
  
  if (val != NULL) {
    b[0] = (byte) min(atoi(val), 255);
    free(val);
  }
}

/************************************[ AROMA EDIFY HANDLERS ]************************************/
//*
//* loadtruefont
//*

Value * AROMA_FONT(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (fonttype, fontpath, size), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    return StringValue(strdup(""));
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  /*
  char zpath[256];
  if (strcmp(name,"fontresload")==0)
    snprintf(zpath,256,"%s/",AROMA_DIR);
  else
    snprintf(zpath,256,"%s","");
  
  int size = atoi(args[2]);
  if (args[0][0]=='0'){
    request_font_change(0,size,zpath);
    if (!ag_loadsmallfont(args[1], size, zpath))
      ag_loadsmallfont("fonts/small",0,NULL);
  }
  else{
    if (!ag_loadbigfont(args[1], size, zpath))
      ag_loadbigfont("fonts/big",0,NULL);
  }
  */
  int size = atoi(args[2]);
  byte isbig = (args[0][0] == '0') ? 0 : 1;
  byte isres = (strcmp(name, "fontresload") == 0) ? 1 : 0;
  if (aroma_has_user_font) {
    char spec[256];
    snprintf(spec, sizeof(spec), "ttf/%s;ttf/DroidSansFallback.ttf;", aroma_user_font_file);
    request_font_change(isbig, size, spec, 1);
  }
  else {
    aui_detect_font_id(args[1]);
    request_font_change(isbig, size, args[1], isres);
  }
  //-- Release Arguments
  _FREEARGS();
  aui_isbgredraw = 1;
  //-- Return
  return StringValue(strdup(""));
}

//*
//* set_theme
//*
Value * AROMA_THEME(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (themename), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    return StringValue(strdup(""));
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Request Theme Change (unless overridden via 3-dot menu theme picker)
  if (!aroma_has_user_theme) {
    snprintf(aroma_theme_request, 64, "%s", args[0]);
    aroma_theme_new_request = 1;
    aui_isbgredraw = 1;
  }
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* package_extract
//*
Value * AROMA_EXTRACT(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (zip_path, destination), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  byte res = 0;
  char dpath[256];
  snprintf(dpath, 256, "%s/%s", AROMA_TMP, args[1]);
  
  if (strcmp("ziptotmp", name) == 0) {
    res = az_extract(args[0], dpath);
  }
  else if (strcmp("restotmp", name) == 0) {
    char zpath[256];
    snprintf(zpath, 256, "%s/%s", AROMA_DIR, args[0]);
    res = az_extract(zpath, dpath);
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (res) {
    return StringValue(strdup("1"));
  }
  
  return StringValue(strdup(""));
}

//*
//* file_getprop, prop
//*
Value * AROMA_FILEGETPROP(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (path, key), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Parse The Prop
  char * result;
  
  if (strcmp(name, "file_getprop") == 0) {
    result = aui_parseprop(args[0], args[1]);
  }
  else if (strcmp(name, "prop") == 0) {
    char path[256];
    snprintf(path, 256, "%s/%s", AROMA_TMP, args[0]);
    result = aui_parseprop(path, args[1]);
  }
  else if (strcmp(name, "zipprop") == 0) {
    result = aui_parsepropzip(args[0], args[1]);
  }
  else if (strcmp(name, "resprop") == 0) {
    char path[256];
    snprintf(path, 256, "%s/%s", AROMA_DIR, args[0]);
    result = aui_parsepropzip(path, args[1]);
  }
  
  if (result == NULL) {
    result = strdup("");
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(result);
}

//*
//* sysprop, property_get
//*
Value * AROMA_RECOVERYPROP(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (key), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Parse The Prop
  char * result = aui_parseprop("/default.prop", args[0]);
  
  if (result == NULL) {
    result = strdup("");
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(result);
}

//*
//* zipread, readfile
//*
Value * AROMA_ZIPREAD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (zip entry path), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Read From Zip
  char * buf = aui_readfromzip(args[0]);
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (buf != NULL) {
    return StringValue(buf);
  }
  
  return StringValue(strdup(""));
}

//*
//* resread, readfile_aroma
//*
Value * AROMA_RESREAD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (zip entry path in aroma dir), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Create Path Into Resource Dir
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_DIR, args[0]);
  //-- Read From Zip
  char * buf = aui_readfromzip(path);
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (buf != NULL) {
    return StringValue(buf);
  }
  
  return StringValue(strdup(""));
}


//*
//* pleasewait
//*
static void aui_ensure_ready(void);

Value * AROMA_PLEASEWAIT(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (wait text), got %d", name, argc);
  }
  
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    avk_printf("  ... %s", args[0]);
    _FREEARGS();
    return StringValue(strdup(""));
  }
  //-- Ensure theme & fonts are loaded before rendering busy overlay (prevents deadlock before first screen)
  aui_ensure_ready();
  //-- Set Busy Text
  char txt[128];
  snprintf(txt, sizeof(txt), "%s", args[0]);
  ag_setbusy_withtext(txt);
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* writetmpfile, write
//*
Value * AROMA_WRITEFILE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (filename, value), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  
  if (strcmp(name, "writetmpfile") == 0) {
    //-- Write String Into TMP File
    aui_writetotmp(args[0], args[1]);
  }
  else if (strcmp(name, "write") == 0) {
    //-- Write String Into Filesystem
    aui_writetofs(args[0], args[1]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* readtmpfile, read
//*
Value * AROMA_GETFILE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (filename), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  char * result = NULL;
  
  if (strcmp(name, "readtmpfile") == 0) {
    //-- Read String from TMP File
    result = aui_readfromtmp(args[0]);
  }
  else if (strcmp(name, "read") == 0) {
    //-- Read String from Filesystem
    result = aui_readfromfs(args[0]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (result != NULL) {
    return StringValue(result);
  }
  
  return StringValue(strdup(""));
}

//*
//* getvar
//*
Value * AROMA_GETVAR(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (variable name), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Get Result
  char * result = aui_getvar(args[0]);
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (result != NULL) {
    return StringValue(result);
  }
  
  return StringValue(strdup(""));
}

//*
//* setvar, appendvar, prependvar
//*
Value * AROMA_SAVEVAR(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (variable name, value), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  
  //-- Save Variable
  if (strcmp(name, "setvar") == 0) {
    //-- setvar
    aui_setvar(args[0], args[1]);
  }
  else if (strcmp(name, "appendvar") == 0) {
    //-- appendvar
    aui_appendvar(args[0], args[1]);
  }
  else if (strcmp(name, "prependvar") == 0) {
    //-- prependvar
    aui_prependvar(args[0], args[1]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* cmp
//*
Value * AROMA_CMP(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (val1, logic, val2), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  byte ret = 0;
  long val1 = atol(args[0]);
  long val2 = atol(args[2]);
  
  //-- Compare
  if (strcmp(args[1], "==") == 0) {
    ret = (val1 == val2) ? 1 : 0;
  }
  else if (strcmp(args[1], ">") == 0) {
    ret = (val1 > val2) ? 1 : 0;
  }
  else if (strcmp(args[1], "<") == 0) {
    ret = (val1 < val2) ? 1 : 0;
  }
  else if (strcmp(args[1], ">=") == 0) {
    ret = (val1 >= val2) ? 1 : 0;
  }
  else if (strcmp(args[1], "<=") == 0) {
    ret = (val1 <= val2) ? 1 : 0;
  }
  else if (strcmp(args[1], "!=") == 0) {
    ret = (val1 != val2) ? 1 : 0;
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (ret) {
    return StringValue(strdup("1"));
  }
  
  return StringValue(strdup(""));
}

//*
//* cal
//*
Value * AROMA_CAL(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (val1, operator, val2), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  long ret = 0;
  long val1 = atol(args[0]);
  long val2 = atol(args[2]);
  
  //-- Calculating
  if (strcmp(args[1], "+") == 0) {
    ret = val1 + val2;
  }
  else if (strcmp(args[1], "-") == 0) {
    ret = val1 - val2;
  }
  else if (strcmp(args[1], "*") == 0) {
    ret = val1 * val2;
  }
  else if (strcmp(args[1], "/") == 0) {
    ret = val1 / val2;
  }
  else if (strcmp(args[1], "\%") == 0) {
    ret = val1 % val2;
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  char retstr[64];
  snprintf(retstr, 64, "%ld", ret);
  return StringValue(strdup(retstr));
}

//*
//* iif
//*
Value * AROMA_IIF(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (logic, trueval, falseval), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Compare
  char * ret = NULL;
  
  if (args[0][0] == '\0') {
    ret = strdup(args[2]);
  }
  else {
    ret = strdup(args[1]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(ret);
}

//*
//* calibrate
//*
Value * AROMA_CALIBRATE(const char * name, State * state, int argc, Expr * argv[]) {
  /*
    if ((argc != 4)&&(argc != 5)) {
      return ErrorAbort(state, "%s() expects 4 or 5 args (div-x, add-x, div-y, add-y, usehack), got %d", name, argc);
    }
  
    //-- This is Busy Function
    ag_setbusy();
  
    //-- Get Arguments
    _INITARGS();
  
    //-- Use Touch Screen Hack, for device without touch-up event
    if (argc==5){
      if (strcmp(args[4],"yes")==0)
        atouch_sethack(1);
      else
        atouch_sethack(0);
    }else
      atouch_sethack(0);
  
    //-- Set Calibration Data
    atouch_set_calibrate((float) strtof(args[0],NULL),atoi(args[1]),(float) strtof(args[2],NULL),atoi(args[3]));
  
    //-- Release Arguments
    _FREEARGS();
  */
  //-- Return
  return StringValue(strdup(""));
}

//*
//* calibrate_matrix
//*
Value * AROMA_CALIBRATE_MATRIX(const char * name, State * state, int argc, Expr * argv[]) {
  /*
    if (argc != 8) {
      return ErrorAbort(state, "%s() expects 8 args, got %d", name, argc);
    }
  
    //-- This is Busy Function
    ag_setbusy();
  
    //-- Get Arguments
    _INITARGS();
  
    AW_CALIBMATRIX matrix;
  	matrix.An = (float)strtof(args[0], NULL);
  	matrix.Bn = (float)strtof(args[1], NULL);
  	matrix.Cn = (float)strtof(args[2], NULL);
  	matrix.Dn = (float)strtof(args[3], NULL);
  	matrix.En = (float)strtof(args[4], NULL);
  	matrix.Fn = (float)strtof(args[5], NULL);
  	matrix.Divider = (float)strtof(args[6], NULL);
  	byte usealt = (byte) atoi(args[7]);
  	atouch_matrix_calibrate(&matrix);
  	atouch_sethack(usealt);
  
    //-- Release Arguments
    _FREEARGS();
  */
  //-- Return
  return StringValue(strdup(""));
}

//*
//* setcolor
//*
Value * AROMA_SETCOLOR(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (color type, hexcolor in string), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert String into Color
  color cl = strtocolor(args[1]);
  
  //-- Set Color Property
  if      (strcmp(args[0], "winbg") == 0) {
    acfg()->winbg = cl;
  }
  else if (strcmp(args[0], "winbg_g") == 0) {
    acfg()->winbg_g = cl;
  }
  else if (strcmp(args[0], "winfg") == 0) {
    acfg()->winfg = cl;
  }
  else if (strcmp(args[0], "winfg_gray") == 0) {
    acfg()->winfg_gray = cl;
  }
  else if (strcmp(args[0], "dialogbg") == 0) {
    acfg()->dialogbg = cl;
  }
  else if (strcmp(args[0], "dialogbg_g") == 0) {
    acfg()->dialogbg_g = cl;
  }
  else if (strcmp(args[0], "dialogfg") == 0) {
    acfg()->dialogfg = cl;
  }
  else if (strcmp(args[0], "textbg") == 0) {
    acfg()->textbg = cl;
  }
  else if (strcmp(args[0], "textfg") == 0) {
    acfg()->textfg = cl;
  }
  else if (strcmp(args[0], "textfg_gray") == 0) {
    acfg()->textfg_gray = cl;
  }
  else if (strcmp(args[0], "controlbg") == 0) {
    acfg()->controlbg = cl;
  }
  else if (strcmp(args[0], "controlbg_g") == 0) {
    acfg()->controlbg_g = cl;
  }
  else if (strcmp(args[0], "controlfg") == 0) {
    acfg()->controlfg = cl;
  }
  else if (strcmp(args[0], "selectbg") == 0) {
    acfg()->selectbg = cl;
  }
  else if (strcmp(args[0], "selectbg_g") == 0) {
    acfg()->selectbg_g = cl;
  }
  else if (strcmp(args[0], "selectfg") == 0) {
    acfg()->selectfg = cl;
  }
  else if (strcmp(args[0], "titlebg") == 0) {
    acfg()->titlebg = cl;
  }
  else if (strcmp(args[0], "titlebg_g") == 0) {
    acfg()->titlebg_g = cl;
  }
  else if (strcmp(args[0], "titlefg") == 0) {
    acfg()->titlefg = cl;
  }
  else if (strcmp(args[0], "dlgtitlebg") == 0) {
    acfg()->dlgtitlebg = cl;
  }
  else if (strcmp(args[0], "dlgtitlebg_g") == 0) {
    acfg()->dlgtitlebg_g = cl;
  }
  else if (strcmp(args[0], "dlgtitlefg") == 0) {
    acfg()->dlgtitlefg = cl;
  }
  else if (strcmp(args[0], "scrollbar") == 0) {
    acfg()->scrollbar = cl;
  }
  else if (strcmp(args[0], "navbg") == 0) {
    acfg()->navbg = cl;
  }
  else if (strcmp(args[0], "navbg_g") == 0) {
    acfg()->navbg_g = cl;
  }
  else if (strcmp(args[0], "border") == 0) {
    acfg()->border = cl;
  }
  else if (strcmp(args[0], "border_g") == 0) {
    acfg()->border_g = cl;
  }
  else if (strcmp(args[0], "progressglow") == 0) {
    acfg()->progressglow = cl;
  }
  
  //-- Background Should Be Redrawed
  aui_isbgredraw = 1;
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}


//*
//* ini_get
//*
Value * AROMA_INI_GET(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (config name), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  char retval[128];
  memset(retval, 0, 128);
  
  //-- Set Property
  if (strcmp(args[0], "roundsize") == 0) {
    snprintf(retval, 128, "%i", acfg()->roundsz);
  }
  else if (strcmp(args[0], "transition") == 0) {
    snprintf(retval, 128, "%s", aui_get_user_transition());
  }
  else if (strcmp(args[0], "net_iface") == 0) {
    snprintf(retval, 128, "%s", ani_net_last_iface());
  }
  else if (strcmp(args[0], "net_detail") == 0) {
    snprintf(retval, 128, "%s", ani_net_last_detail());
  }
  else if (strcmp(args[0], "haptics") == 0) {
    snprintf(retval, 128, "%d", ani_settings_get_haptics() ? 1 : 0);
  }
  else if (strcmp(args[0], "sound") == 0) {
    snprintf(retval, 128, "%d", ani_settings_get_sound() ? 1 : 0);
  }
  else if (strcmp(args[0], "sound_pack") == 0) {
    snprintf(retval, 128, "%s", ani_settings_get_sound() ? ani_settings_get_sound_pack() : "silent");
  }
  else if (strcmp(args[0], "touch_rot") == 0) {
    snprintf(retval, 128, "%d", ani_settings_get_touch_rot());
  }
  else if (strcmp(args[0], "button_roundsize") == 0) {
    snprintf(retval, 128, "%i", acfg()->btnroundsz);
  }
  else if (strcmp(args[0], "window_roundsize") == 0) {
    snprintf(retval, 128, "%i", acfg()->winroundsz);
  }
  else if (strcmp(args[0], "transition_frame") == 0) {
    snprintf(retval, 128, "%i", acfg()->fadeframes);
  }
  else if (strcmp(args[0], "vibrate") == 0) {
    snprintf(retval, 128, "%i", acfg()->vibrate);
  }
  else if (strcmp(args[0], "icon_next") == 0) {
    snprintf(retval, 128, "%s", acfg()->icon_next);
  }
  else if (strcmp(args[0], "icon_back") == 0) {
    snprintf(retval, 128, "%s", acfg()->icon_back);
  }
  else if (strcmp(args[0], "volkey") == 0) {
    snprintf(retval, 128, "%s", a_volkey_mode() ? "1" : "0");
  }
  else if (strcmp(args[0], "android_gui") == 0) {
    snprintf(retval, 128, "%s", (ag_backend() == 3) ? "1" : "0");
  }
  else if (strcmp(args[0], "bootmode") == 0) {
    snprintf(retval, 128, "%s", (ag_backend() == 3 || ag_android_is_booted_env()) ? "1" : "0");
  }
  else if (strcmp(args[0], "accent") == 0) {
    snprintf(retval, 128, "%s", aui_get_user_accent());
  }
  else if (strcmp(args[0], "theme") == 0) {
    const char * t = acfg()->themename[0] ? acfg()->themename : aroma_theme_request;
    snprintf(retval, 128, "%s", t[0] ? t : "generic");
  }
  else if (strcmp(args[0], "slot") == 0) {
    aui_get_slot_suffix(retval, sizeof(retval));
  }
  else if (strcmp(args[0], "text_ok") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_ok);
  }
  else if (strcmp(args[0], "text_next") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_next);
  }
  else if (strcmp(args[0], "text_back") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_back);
  }
  else if (strcmp(args[0], "text_yes") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_yes);
  }
  else if (strcmp(args[0], "text_no") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_no);
  }
  else if (strcmp(args[0], "text_about") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_about);
  }
  else if (strcmp(args[0], "text_calibrating") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_calibrating);
  }
  else if (strcmp(args[0], "text_quit") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_quit);
  }
  else if (strcmp(args[0], "text_quit_msg") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_quit_msg);
  }
  else if (strcmp(args[0], "rom_name") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_name);
  }
  else if (strcmp(args[0], "rom_version") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_version);
  }
  else if (strcmp(args[0], "rom_author") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_author);
  }
  else if (strcmp(args[0], "rom_device") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_device);
  }
  else if (strcmp(args[0], "rom_date") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_date);
  }
  else if (strcmp(args[0], "customkeycode_up") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_up);
  }
  else if (strcmp(args[0], "customkeycode_down") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_down);
  }
  else if (strcmp(args[0], "customkeycode_select") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_select);
  }
  else if (strcmp(args[0], "customkeycode_back") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_back);
  }
  else if (strcmp(args[0], "customkeycode_menu") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_menu);
  }
  else if (strcmp(args[0], "dp") == 0) {
    snprintf(retval, 128, "%i", agdp());
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(retval));
}

//*
//* ini_set
//*
Value * AROMA_INI_SET(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (config name, config value in string), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  byte valint = (byte) min(atoi(args[1]), 255);
  int  valkey = (int) atoi(args[1]);
  
  //-- Set Property
  if      (strcmp(args[0], "roundsize") == 0) {
    acfg()->roundsz = valint;
  }
  else if (strcmp(args[0], "button_roundsize") == 0) {
    acfg()->btnroundsz = valint;
  }
  else if (strcmp(args[0], "window_roundsize") == 0) {
    acfg()->winroundsz = valint;
  }
  else if (strcmp(args[0], "vibrate") == 0) {
    if (valint > 10) {
      valint = 10;
    }
    else if (valint < 0) {
      valint = 0;
    }
    
    acfg()->vibrate = valint;
    set_vibrate_rate(acfg()->vibrate);
  }
  else if (strcmp(args[0], "transition") == 0) {
    if (!aroma_has_user_transition) {
      if (strcmp(args[1], "slide") == 0)      transition_style = 0;
      else if (strcmp(args[1], "stack") == 0) transition_style = 4;
      else if (strcmp(args[1], "fade") == 0)  transition_style = 8;
      else if (strcmp(args[1], "zoom") == 0)  transition_style = 10;
      else if (strcmp(args[1], "none") == 0)  transition_style = 12;
    }
  }
  else if (strcmp(args[0], "icon_next") == 0) {
    snprintf(acfg()->icon_next, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "icon_back") == 0) {
    snprintf(acfg()->icon_back, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "transition_frame") == 0) {
    acfg()->fadeframes = valint;
  }
  else if (strcmp(args[0], "text_ok") == 0) {
    snprintf(acfg()->text_ok, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_next") == 0) {
    snprintf(acfg()->text_next, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_back") == 0) {
    snprintf(acfg()->text_back, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_yes") == 0) {
    snprintf(acfg()->text_yes, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_no") == 0) {
    snprintf(acfg()->text_no, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_about") == 0) {
    snprintf(acfg()->text_about, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_calibrating") == 0) {
    snprintf(acfg()->text_calibrating, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_quit") == 0) {
    snprintf(acfg()->text_quit, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_quit_msg") == 0) {
    snprintf(acfg()->text_quit_msg, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_name") == 0) {
    snprintf(acfg()->rom_name, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_version") == 0) {
    snprintf(acfg()->rom_version, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_author") == 0) {
    snprintf(acfg()->rom_author, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_device") == 0) {
    snprintf(acfg()->rom_device, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_date") == 0) {
    snprintf(acfg()->rom_date, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "customkeycode_up") == 0) {
    acfg()->ckey_up = valkey;
  }
  else if (strcmp(args[0], "customkeycode_down") == 0) {
    acfg()->ckey_down = valkey;
  }
  else if (strcmp(args[0], "customkeycode_select") == 0) {
    acfg()->ckey_select = valkey;
  }
  else if (strcmp(args[0], "customkeycode_back") == 0) {
    acfg()->ckey_back = valkey;
  }
  else if (strcmp(args[0], "customkeycode_menu") == 0) {
    acfg()->ckey_menu = valkey;
  }
  //-- Force Color Space
  else if (strcmp(args[0], "force_colorspace") == 0) {
    if (strcasecmp(args[1], "rgba") == 0) {
      ag_changecolorspace(0, 8, 16, 24);
    }
    else if (strcasecmp(args[1], "abgr") == 0) {
      ag_changecolorspace(24, 16, 8, 0);
    }
    else if (strcasecmp(args[1], "argb") == 0) {
      ag_changecolorspace(8, 16, 24, 0);
    }
    else if (strcasecmp(args[1], "bgra") == 0) {
      ag_changecolorspace(16, 8, 0, 24);
    }
  }
  else if (strcmp(args[0], "dp") == 0) {
    set_agdp(valint);
  }
  
  //-- Background Should Be Redrawed
  aui_isbgredraw = 1;
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

static void aui_draw_splash_png(CANVAS * dst, PNGCANVAS * p) {
  if (p == NULL || p->w <= 0 || p->h <= 0) return;
  int maxW = (agw() * 9) / 10;
  int maxH = (agh() * 8) / 10;
  if (p->w <= maxW && p->h <= maxH) {
    apng_draw(dst, p, (agw() - p->w) / 2, (agh() - p->h) / 2);
  }
  else {
    int dw = p->w;
    int dh = p->h;
    if (dw > maxW) {
      dh = (dh * maxW) / dw;
      dw = maxW;
    }
    if (dh > maxH) {
      dw = (dw * maxH) / dh;
      dh = maxH;
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    apng_stretch(dst, p, (agw() - dw) / 2, (agh() - dh) / 2, dw, dh, 0, 0, p->w, p->h);
  }
}

static byte ani_boot_chime_played = 0;

//*
//* anisplash
//*
Value * AROMA_ANISPLASH(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if (argc < 3) {
    return ErrorAbort(state, "%s() expects at least 2 args (loop count, [image name, duration]), got %d", name, argc);
  }
  else if (((argc - 1) % 2) != 0) {
    return ErrorAbort(state, "%s() expects (1 + 2 * numframes) args (loop count, [image name, duration]), got %d", name, argc);
  }
  
  int frame_n = (argc - 1) / 2;
  
  if (frame_n > 32) {
    return ErrorAbort(state, "%s() Number of max frame was 32, got %s frames", name, frame_n);
  }
  if (a_volkey_mode()) {
    return StringValue(strdup(""));
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  int loop_n = atoi(args[0]);
  //-- Set Temporary Background
  CANVAS tmpbg;
  ag_canvas(&tmpbg, agw(), agh());
  ag_draw(&tmpbg, agc(), 0, 0);
  //-- Create Splash BG
  CANVAS splashbg;
  ag_canvas(&splashbg, agw(), agh());
  ag_blur(&splashbg, agc(), agdp() * 2);
  PNGCANVAS * ap = malloc(sizeof(PNGCANVAS) * frame_n);
  int    *    ad = malloc(sizeof(int) * frame_n);
  byte    *   au = malloc(sizeof(byte) * frame_n);
  //-- Load PNG
  int frame;
  
  for (frame = 0; frame < frame_n; frame++) {
    ad[frame] = atoi(args[(frame * 2) + 2]);
    
    if (apng_load(&(ap[frame]), args[(frame * 2) + 1])) {
      au[frame] = 1;
    }
    else {
      au[frame] = 0;
    }
  }
  
  byte firstime = 1;
  if (!ani_boot_chime_played) {
    ani_boot_chime_played = 1;
    ani_audio_play("boot");
  }
  
  while (loop_n-- > 0) {
    //-- Load PNG
    for (frame = 0; frame < frame_n; frame++) {
      //-- Draw BG
      ag_draw(NULL, &splashbg, 0, 0);
      
      //-- Draw Frame
      if (au[frame]) {
        PNGCANVAS * p = &ap[frame];
        aui_draw_splash_png(NULL, p);
      }
      
      //-- Wait The Fade Transition
      if (firstime) {
        ag_sync_fade(acfg()->fadeframes);
        firstime = 0;
      }
      else {
        ag_sync();
      }
      
      usleep(1000 * ad[frame]);
    }
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Release
  for (frame = 0; frame < frame_n; frame++) {
    if (au[frame]) {
      apng_close(&ap[frame]);
    }
  }
  
  free(ap);
  free(ad);
  free(au);
  //-- Redraw Previous Display
  ag_draw(NULL, &tmpbg, 0, 0);
  ag_sync_fade_wait(acfg()->fadeframes);
  //-- Cleanup
  ag_ccanvas(&splashbg);
  ag_ccanvas(&tmpbg);
  //-- Return
  return StringValue(strdup(""));
}

//*
//* splash
//*
Value * AROMA_SPLASH(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (delay in milisecond, image name), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    return StringValue(strdup(""));
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  int delayint = atoi(args[0]);
  //-- Set Temporary Background
  CANVAS tmpbg;
  ag_canvas(&tmpbg, agw(), agh());
  ag_draw(&tmpbg, agc(), 0, 0);
  //-- Create Splash BG
  CANVAS splashbg;
  ag_canvas(&splashbg, agw(), agh());
  ag_blur(&splashbg, agc(), agdp() * 2);
  //-- Load PNG
  PNGCANVAS ap;
  
  if (apng_load(&ap, args[1])) {
    aui_draw_splash_png(&splashbg, &ap);
    apng_close(&ap);
  }
  
  ag_draw(NULL, &splashbg, 0, 0);
  if (!ani_boot_chime_played) {
    ani_boot_chime_played = 1;
    ani_audio_play("boot");
  }
  //-- Release Arguments
  _FREEARGS();
  //-- Wait The Fade Transition
  ag_sync_fade(acfg()->fadeframes);
  //-- Wait the splash timeout
  usleep(1000 * delayint);
  //-- Redraw Previous Display
  ag_draw(NULL, &tmpbg, 0, 0);
  ag_sync_fade_wait(acfg()->fadeframes);
  //-- Cleanup
  ag_ccanvas(&splashbg);
  ag_ccanvas(&tmpbg);
  //-- Return
  return StringValue(strdup(""));
}

//*
//* viewbox
//*
Value * AROMA_VIEWBOX(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  //-- is plain textbox or agreement
  byte isplain = (strcmp(name, "viewbox") == 0) ? 1 : 0;
  
  if (isplain) {
    if (argc != 3) {
      return ErrorAbort(state, "%s() expects 3 args (title,desc,ico), got %d", name, argc);
    }
  }
  else {
    if ((argc != 6) && (argc != 5) && (argc != 4)) {
      return ErrorAbort(state, "%s() expects 4, 5 or 6 args (title,desc,ico,check_text [,initial_check,variablename]), got %d", name, argc);
    }
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0, is_chk = 0;
    avk_viewbox(isplain, argc, args, can_back, &go_back, &is_chk);
    if (!isplain && argc == 6) {
      aui_setvar(args[5], is_chk ? "1" : "");
    }
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(is_chk ? "1" : ""));
  }
  //-- Init Background
  aui_setbg(args[0]);
  char text[1024];
  snprintf(text, 1024, "%s", args[1]);
  //-- Init Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Draw Navigation Bar
  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  int  m3_cbY     = 0;
  byte m3_scroll  = 0;
  int  m3_scrollY = 0;
  int  m3_scrollH = 0;

  if (aui_is_m3()) {
    int cardX   = pad;
    int cardW   = chkW;
    int inPad   = agdp() * 6;
    int innerX  = cardX + inPad;
    int innerW  = cardW - (inPad * 2);
    int cbAreaH = (!isplain) ? (agdp() * 26 + pad) : 0;
    int imgS    = agdp() * 24;
    int gapY    = agdp() * 5;

    if (apng_load(&ap, args[2])) {
      imgE = 1;
      imgW = imgS;
      imgH = imgS;
    }

    int txtH   = ag_txtheight(innerW, text, 0);
    int headH  = imgE ? (imgH + gapY) : 0;
    int needH  = inPad + headH + txtH + inPad;
    int availH = chkH - cbAreaH;
    int cardR  = agdp() * 8;

    if (needH <= availH) {
      /* Snug full-width Material 3 Hero Card (zero wasted left gutter!) */
      int cardY = chkY;
      int cardH = needH;
      ag_roundgrad(&aui_win_bg, cardX, cardY, cardW, cardH, acfg()->border, acfg()->border, cardR);
      ag_roundgrad(&aui_win_bg, cardX + 1, cardY + 1, cardW - 2, cardH - 2, acfg()->dialogbg, acfg()->dialogbg, max(cardR - 1, 1));
      int curY = cardY + inPad;
      if (imgE) {
        apng_stretch(&aui_win_bg, &ap, cardX + ((cardW - imgW) / 2), curY, imgW, imgH, 0, 0, ap.w, ap.h);
        apng_close(&ap);
        curY += imgH + gapY;
      }
      ag_text(&aui_win_bg, innerW, innerX, curY, text, acfg()->dialogfg, 0);
      m3_cbY = cardY + cardH + pad;
    }
    else {
      /* Long viewbox text: centered hero icon above a scrollable Material 3 text card */
      int curY = chkY;
      if (imgE) {
        apng_stretch(&aui_win_bg, &ap, cardX + ((cardW - imgW) / 2), curY, imgW, imgH, 0, 0, ap.w, ap.h);
        apng_close(&ap);
        curY += imgH + pad;
      }
      m3_scroll  = 1;
      m3_scrollY = curY;
      m3_scrollH = (chkY + availH) - curY;
      if (m3_scrollH < agdp() * 32) m3_scrollH = agdp() * 32;
      m3_cbY = m3_scrollY + m3_scrollH + pad;
    }

    if (!isplain) {
      int cbCardH = agdp() * 24;
      ag_roundgrad(&aui_win_bg, cardX, m3_cbY, cardW, cbCardH, acfg()->border, acfg()->border, agdp() * 7);
      ag_roundgrad(&aui_win_bg, cardX + 1, m3_cbY + 1, cardW - 2, cbCardH - 2, acfg()->dialogbg, acfg()->dialogbg, agdp() * 6);
    }
  }
  else {
    if (apng_load(&ap, args[2])) {
      imgE  = 1;
      imgW  = min(ap.w, agdp() * 30);
      imgH  = min(ap.h, agdp() * 30);
      imgA  = imgW;
      tifX += imgA;
    }
    
    int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
    
    if (imgE) {
      if (txtH < imgH) {
        tifY += (imgH - txtH) / 2;
        txtH = imgH;
      }
      
      apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
      apng_close(&ap);
    }
    
    //-- Draw Text
    ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
    ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);
    
    //-- Draw Separator
    if (!isplain) {
      color sepcl = ag_calculatealpha(acfg()->winbg, AG_COLOR_BLACK, 80);
      color sepcb = ag_calculatealpha(acfg()->winbg, AG_COLOR_WHITE, 127);
      ag_rect(&aui_win_bg, tifX, tifY + pad + txtH, chkW - ((pad * 2) + imgA), 1, sepcl);
      ag_rect(&aui_win_bg, tifX, tifY + pad + txtH + 1, chkW - ((pad * 2) + imgA), 1, sepcb);
    }
    
    //-- Resize Checkbox Size & Pos
    chkY += txtH + pad;
    chkH -= txtH + pad;
  }
  //-- Create Window
  AWINDOWP hWin   = aw(&aui_win_bg);
  if (m3_scroll) {
    actext(hWin, agdp() * 2, m3_scrollY, agw() - (agdp() * 4), m3_scrollH, text, 0);
  }
  ACONTROLP txtcb = NULL;
  
  if (!isplain) {
    byte initial_chk = 0;
    
    if (argc > 4) {
      if (atoi(args[4]) != 0) {
        initial_chk = 1;
      }
    }
    
    //-- Check Box
    int chkaH = agdp() * 20;
    if (aui_is_m3()) {
      txtcb = accb(hWin, pad + (agdp() * 4), m3_cbY + (agdp() * 2), chkW - (agdp() * 8), chkaH, args[3], initial_chk);
    }
    else {
      txtcb = accb(hWin, tifX, tifY + (pad * 2) + (chkY - (aui_minY + pad) - pad), chkW - ((pad * 2) + imgA), chkaH + pad, args[3], initial_chk);
    }
  }
  
  /*
  //-- BACK BUTTON
  if ((aparse_backpos>0)&&(aparse_backpos>aparse_installpos)){
    acbutton(
      hWin,
      pad,btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_back,0,
      5
    );
  }
  
  //-- NEXT BUTTON
  ACONTROLP nxtbtn=acbutton(
    hWin,
    pad+(agdp()*2)+(chkW/2),btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_next,0,
    6
  );
  */
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  else if (aparse_installpos > 0 && ani_log_has_install_log()) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, NULL, "Save Logs", 4, 8);
  }
  
  ACONTROLP nxtbtn = imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
  char save_var_name[256];
  
  if (argc == 6) {
    //-- Save Variable Name
    snprintf(save_var_name, 256, "%s", args[5]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Dispatch Message
  aw_show_ex(hWin, is_back_request, 0, menubtn);
  /*
  aw_show(hWin);
  aw_setfocus(hWin, menubtn);
  */
  byte ondispatch     = 1;
  byte is_checked     = 0;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6: {
          //-- NEXT Button
          if (!isplain) {
            if (accb_ischecked(txtcb)) {
              is_checked = 1;
              
              if (argc == 6) {
                //-- Save Into Variable
                aui_setvar(save_var_name, "1");
              }
            }
            else {
              is_checked = 0;
              
              if (argc == 6) {
                //-- Save Into Variable
                aui_setvar(save_var_name, "");
              }
            }
          }
          
          ondispatch = 0;
        }
        break;
        
      case 5: {
          //-- BACK
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            ondispatch      = 0;
          }
        }
        break;
        
      case 4: {
          //-- EXIT
          func_pos        = -4;
          ondispatch      = 0;
        }
        break;
        
      case 7: {
          //-- LIVE THEME RELOAD ON CURRENT STEP
          aparse_startpos = func_pos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;

      case 8: {
          //-- SAVE / VIEW AUTO-SAVED INSTALL LOG ON POST-INSTALL SCREENS
          if (aparse_installpos > 0 && ani_log_has_install_log()) {
            ani_log_show_save_dialog(hWin);
          }
        }
        break;
    }
  }
  
  //-- Window
  aw_destroy(hWin);
  
  //-- Return
  if (aparse_isback) {
    return NULL;
  }
  
  _FINISHBACK();
  
  //-- Return Value
  if (is_checked) {
    return StringValue(strdup("1"));
  }
  
  return StringValue(strdup(""));
}

//*
//* textbox, agreebox
//*
Value * AROMA_TEXTBOX(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  //-- is plain textbox or agreement
  byte isplain = (strcmp(name, "textbox") == 0) ? 1 : 0;
  
  if ((isplain) && (argc != 4)) {
    return ErrorAbort(state, "%s() expects 4 args (title,desc,ico,text), got %d", name, argc);
  }
  else if ((!isplain) && (argc != 6)) {
    return ErrorAbort(state, "%s() expects 5 args (title,desc,ico,text,agreetext,unchkmessage), got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0, go_exit = 0;
    avk_textbox(isplain, argc, args, can_back, &go_back, &go_exit);
    _FREEARGS();
    if (go_exit) {
      return NULL;
    }
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }
  //-- Init Background
  aui_setbg(args[0]);
  char text[256];
  snprintf(text, 256, "%s", args[1]);
  //-- Unchecked Alert Message
  char unchkmsg[256];
  
  if (!isplain) {
    snprintf(unchkmsg, 256, "%s", args[5]);
  }
  
  //-- Title Text
  char titletxt[64];
  snprintf(titletxt, 64, "%s", args[0]);
  //-- Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Draw Navigation Bar
  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }
  
  int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);
  //-- Resize Checkbox Size & Pos
  chkY += txtH + pad;
  chkH -= txtH + pad;
  //-- Create Window
  AWINDOWP hWin   = aw(&aui_win_bg);
  //-- Create Controls
  ACONTROLP txtbox;
  ACONTROLP agreecb;
  
  if (isplain) {
    txtbox = actext(hWin, -1, chkY, chkW + (pad * 2) + 2, chkH + pad, args[3], 0);
  }
  else {
    //-- Check Box
    int chkaH         = agdp() * 20;
    int textBoxH      = chkH - (chkaH);
    txtbox            = actext(hWin, -1, chkY, chkW + (pad * 2) + 2, textBoxH, args[3], 0);
    agreecb           = accb(hWin, pad, chkY + textBoxH, chkW, chkaH + pad, args[4], 0);
  }
  
  /*
  //-- BACK BUTTON
  if ((aparse_backpos>0)&&(aparse_backpos>aparse_installpos)){
    acbutton(
      hWin,
      pad,btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_back,0,
      5
    );
  }
  
  //-- NEXT BUTTON
  ACONTROLP nxtbtn=acbutton(
    hWin,
    pad+(agdp()*2)+(chkW/2),btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_next,0,
    6
  );
  */
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  else if (aparse_installpos > 0 && ani_log_has_install_log()) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, NULL, "Save Logs", 4, 8);
  }
  
  ACONTROLP nxtbtn = imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
  //-- Release Arguments
  _FREEARGS();
  //-- Dispatch Message
  aw_show_ex(hWin, is_back_request, 0, menubtn);
  /*
    aw_show(hWin);
    aw_setfocus(hWin, menubtn);
  */
  byte ondispatch     = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6: {
          if (!isplain) {
            if (!accb_ischecked(agreecb)) {
              aw_alert(hWin, titletxt, unchkmsg, "@alert", acfg()->text_ok);
            }
            else {
              ondispatch = 0;
            }
          }
          else {
            ondispatch = 0;
          }
        }
        break;
        
      case 5: {
          //-- BACK
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            ondispatch      = 0;
          }
        }
        break;
        
      case 4: {
          //-- EXIT
          func_pos        = -4;
          ondispatch      = 0;
        }
        break;
        
      case 7: {
          //-- LIVE THEME RELOAD ON CURRENT STEP
          aparse_startpos = func_pos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;

      case 8: {
          //-- SAVE / VIEW AUTO-SAVED INSTALL LOG ON POST-INSTALL SCREENS
          if (aparse_installpos > 0 && ani_log_has_install_log()) {
            ani_log_show_save_dialog(hWin);
          }
        }
        break;
    }
  }
  
  //-- Destroy Window
  aw_destroy(hWin);
  
  //-- Finish
  if (aparse_isback) {
    return NULL;
  }
  
  _FINISHBACK();
  return StringValue(strdup(""));
}

//*
//* checkbox & optionbox hybrid
//*
Value * AROMA_CHECKOPT(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  
  if (argc < 8) {
    return ErrorAbort(state, "%s() expects more than 7 args, got %d", name, argc);
  }
  else if ((argc - 4) % 4 != 0) {
    return ErrorAbort(state, "%s() expects 4 args + 4 args per items, got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    char vk_path[256];
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    snprintf(vk_path, 256, "%s/%s", AROMA_TMP, args[3]);
    avk_form(argc, args, vk_path, can_back, &go_back);
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }
  //-- Variable Def
  int i;
  //-- Init Background
  aui_setbg(args[0]);
  //-- Init Strings
  char path[256];
  char text[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, args[3]);
  snprintf(text, 256, "%s", args[1]);
  //-- Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Draw Navigation Bar
  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }
  
  int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);
  //-- Resize Checkbox Size & Pos
  chkY += txtH + pad;
  chkH -= txtH + pad;
  //-- Create Window
  AWINDOWP hWin   = aw(&aui_win_bg);
  //-- Check Box
  ACONTROLP chk1  = acchkopt(hWin, 0, chkY, chkW + (pad * 2), chkH + pad);
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  else if (aparse_installpos > 0 && ani_log_has_install_log()) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, NULL, "Save Logs", 4, 8);
  }
  
  ACONTROLP nxtbtn = imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
  //-- Populate Checkbox Items
  char propkey[64];
  char groupiid[64][32];
  int idx = 0;
  int group_id = 0;
  snprintf(groupiid[0], 32, "root");
  
  for (i = 4; i < argc; i += 4) {
    char * vtype = args[i + 3];
    
    if (strcmp("group", vtype) == 0) {
      if (group_id < 63) {
        if (acchkopt_addgroup(chk1, args[i], args[i + 1], args[i + 2])) {
          group_id++;
          snprintf(groupiid[group_id], 32, "%s", args[i]);
          idx = 0;
        }
      }
    }
    else if (strcmp("hide", vtype) != 0) {
      byte itemtype = 0;
      byte itemcheck = 0;
      
      if (strcmp("select", vtype) == 0) {
        itemtype = 1;
      }
      else if (strcmp("select.selected", vtype) == 0) {
        itemtype = 1;
        itemcheck = 1;
      }
      else if (strcmp("check.checked", vtype) == 0) {
        itemcheck = 1;
      }
      
      byte defchk = itemcheck;
      idx++;
      
      if (itemtype) {
        char * savedsel = aui_parseprop(path, groupiid[group_id]);
        
        if (savedsel != NULL) {
          defchk = (strcmp(savedsel, args[i]) == 0) ? 1 : 0;
          free(savedsel);
        }
        
        acchkopt_add(chk1, args[i], args[i + 1], args[i + 2], defchk, 1);
      }
      else {
        char * res = aui_parseprop(path, args[i]);
        
        if (res != NULL) {
          defchk = (strcmp(res, "1") == 0) ? 1 : 0;
          free(res);
        }
        
        acchkopt_add(chk1, args[i], args[i + 1], args[i + 2], defchk, 0);
      }
    }
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Dispatch Message
  aw_show_ex(hWin, is_back_request, 0, menubtn);
  /*
    aw_show(hWin);
    aw_setfocus(hWin, menubtn);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6:
        ondispatch = 0;
        break;
        
      case 5: {
          //-- BACK
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            ondispatch      = 0;
          }
        }
        break;
        
      case 4: {
          //-- EXIT
          func_pos        = -4;
          ondispatch      = 0;
        }
        break;
        
      case 7: {
          //-- LIVE THEME RELOAD ON CURRENT STEP
          aparse_startpos = func_pos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;

      case 8: {
          //-- SAVE / VIEW AUTO-SAVED INSTALL LOG ON POST-INSTALL SCREENS
          if (aparse_installpos > 0 && ani_log_has_install_log()) {
            ani_log_show_save_dialog(hWin);
          }
        }
        break;
    }
  }
  
  //-- Collecting Items:
  FILE * fp = fopen(path, "wb");
  
  if (fp != NULL) {
    int itemcnt = acchkopt_itemcount(chk1);
    
    //-- CHECK BOX ITEM
    for (i = 0; i < itemcnt; i++) {
      if (!acchkopt_isgroup(chk1, i)) {
        if (!acchkopt_itemtype(chk1, i)) {
          byte state = acchkopt_ischecked(chk1, i);
          snprintf(propkey, 64, "%s=%d\n", acchkopt_getitemiid(chk1, i), state);
          fwrite(propkey, 1, strlen(propkey), fp);
        }
      }
    }
    
    //-- OPTIONBOX ITEM
    for (i = 0; i <= group_id; i++) {
      int selidx   = acchkopt_getselectedindex(chk1, i);
      
      if (selidx != -1) {
        snprintf(propkey, 64, "%s=%s\n", groupiid[i], acchkopt_getitemiid(chk1, selidx));
        fwrite(propkey, 1, strlen(propkey), fp);
      }
    }
    
    fclose(fp);
  }
  
  //-- Destroy Window
  aw_destroy(hWin);
  
  //-- Finish
  if (aparse_isback) {
    return NULL;
  }
  
  _FINISHBACK();
  return StringValue(strdup(""));
}

//*
//* checkbox
//*
Value * AROMA_CHECKBOX(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  
  if (argc < 7) {
    return ErrorAbort(state, "%s() expects more than 7 args, got %d", name, argc);
  }
  else if ((argc - 4) % 3 != 0) {
    return ErrorAbort(state, "%s() expects 4 args + 3 args per items, got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    char vk_path[256];
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    snprintf(vk_path, 256, "%s/%s", AROMA_TMP, args[3]);
    avk_checkbox(argc, args, vk_path, can_back, &go_back);
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }
  //-- Variable Def
  int i;
  //-- Init Background
  aui_setbg(args[0]);
  //-- Init Strings
  char path[256];
  char text[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, args[3]);
  snprintf(text, 256, "%s", args[1]);
  //-- Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Draw Navigation Bar
  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }
  
  int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);
  //-- Resize Checkbox Size & Pos
  chkY += txtH + pad;
  chkH -= txtH + pad;
  //-- Create Window
  AWINDOWP hWin   = aw(&aui_win_bg);
  //-- Check Box
  ACONTROLP chk1  = accheck(hWin, 0, chkY, chkW + (pad * 2), chkH + pad);
  /*
  //-- BACK BUTTON
  if ((aparse_backpos>0)&&(aparse_backpos>aparse_installpos)){
    acbutton(
      hWin,
      pad,btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_back,0,
      5
    );
  }
  
  //-- NEXT BUTTON
  ACONTROLP nxtbtn=acbutton(
    hWin,
    pad+(agdp()*2)+(chkW/2),btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_next,0,
    6
  );
  */
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  else if (aparse_installpos > 0 && ani_log_has_install_log()) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, NULL, "Save Logs", 4, 8);
  }
  
  ACONTROLP nxtbtn = imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
  //-- Populate Checkbox Items
  char propkey[64];
  int idx = 0;
  int group_id = 0;
  
  for (i = 4; i < argc; i += 3) {
    byte defchk = (byte) atoi(args[i + 2]);
    
    if (defchk == 2) {
      if (accheck_addgroup(chk1, args[i], args[i + 1])) {
        group_id++;
        idx = 0;
      }
    }
    else if (defchk != 3) {
      idx++;
      snprintf(propkey, 64, "item.%d.%d", group_id, idx);
      char * res = aui_parseprop(path, propkey);
      
      if (res != NULL) {
        defchk = (strcmp(res, "1") == 0) ? 1 : 0;
        free(res);
      }
      
      accheck_add(chk1, args[i], args[i + 1], defchk);
    }
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Dispatch Message
  aw_show_ex(hWin, is_back_request, 0, menubtn);
  /*
    aw_show(hWin);
    aw_setfocus(hWin, menubtn);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6:
        ondispatch = 0;
        break;
        
      case 5: {
          //-- BACK
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            ondispatch      = 0;
          }
        }
        break;
        
      case 4: {
          //-- EXIT
          func_pos        = -4;
          ondispatch      = 0;
        }
        break;
        
      case 7: {
          //-- LIVE THEME RELOAD ON CURRENT STEP
          aparse_startpos = func_pos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;

      case 8: {
          //-- SAVE / VIEW AUTO-SAVED INSTALL LOG ON POST-INSTALL SCREENS
          if (aparse_installpos > 0 && ani_log_has_install_log()) {
            ani_log_show_save_dialog(hWin);
          }
        }
        break;
    }
  }
  
  //-- Collecting Items:
  FILE * fp = fopen(path, "wb");
  
  if (fp != NULL) {
    int itemcnt = accheck_itemcount(chk1);
    
    for (i = 0; i < itemcnt; i++) {
      if (!accheck_isgroup(chk1, i)) {
        byte state = accheck_ischecked(chk1, i);
        snprintf(propkey, 64, "item.%d.%d=%d\n", accheck_getgroup(chk1, i), accheck_getgroupid(chk1, i) + 1, state);
        fwrite(propkey, 1, strlen(propkey), fp);
      }
    }
    
    fclose(fp);
  }
  
  //-- Destroy Window
  aw_destroy(hWin);
  
  //-- Finish
  if (aparse_isback) {
    return NULL;
  }
  
  _FINISHBACK();
  return StringValue(strdup(""));
}

//*
//* selectbox
//*
Value * AROMA_SELECTBOX(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  
  if (argc < 7) {
    return ErrorAbort(state, "%s() expects more than 7 args, got %d", name, argc);
  }
  else if ((argc - 4) % 3 != 0) {
    return ErrorAbort(state, "%s() expects 4 args + 3 args per items, got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    char vk_path[256];
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    snprintf(vk_path, 256, "%s/%s", AROMA_TMP, args[3]);
    avk_selectbox(argc, args, vk_path, can_back, &go_back);
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }
  //-- Variable Def
  int i;
  //-- Init Background
  aui_setbg(args[0]);
  //-- Init Strings
  char path[256];
  char text[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, args[3]);
  snprintf(text, 256, "%s", args[1]);
  //-- Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Draw Navigation Bar
  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }
  
  int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);
  //-- Resize Checkbox Size & Pos
  chkY += txtH + pad;
  chkH -= txtH + pad;
  //-- Create Window
  AWINDOWP hWin   = aw(&aui_win_bg);
  //-- Check Box
  ACONTROLP opt1  = acopt(hWin, 0, chkY, chkW + (pad * 2), chkH + pad);
  /*
  //-- BACK BUTTON
  if ((aparse_backpos>0)&&(aparse_backpos>aparse_installpos)){
    acbutton(
      hWin,
      pad,btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_back,0,
      5
    );
  }
  
  //-- NEXT BUTTON
  ACONTROLP nxtbtn=acbutton(
    hWin,
    pad+(agdp()*2)+(chkW/2),btnY,(chkW/2)-(agdp()*2),bntH,acfg()->text_next,0,
    6
  );
  */
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  else if (aparse_installpos > 0 && ani_log_has_install_log()) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, NULL, "Save Logs", 4, 8);
  }
  
  ACONTROLP nxtbtn = imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
  char propkey[64];
  //-- Populate Checkbox Items
  int group_id = 0;
  int idx      = 0;
  
  for (i = 4; i < argc; i += 3) {
    byte defchk = (byte) atoi(args[i + 2]);
    
    if (defchk == 2) {
      if (acopt_addgroup(opt1, args[i], args[i + 1])) {
        group_id++;
        idx      = 0;
      }
    }
    else if (defchk != 3) {
      idx++;
      snprintf(propkey, 64, "selected.%d", group_id);
      char * savedsel = aui_parseprop(path, propkey);
      snprintf(propkey, 64, "%d", idx);
      
      if (savedsel != NULL) {
        defchk = (strcmp(savedsel, propkey) == 0) ? 1 : 0;
        free(savedsel);
      }
      
      acopt_add(opt1, args[i], args[i + 1], defchk);
    }
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Dispatch Message
  aw_show_ex(hWin, is_back_request, 0, menubtn);
  /*
    aw_show(hWin);
    aw_setfocus(hWin, menubtn);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6: {
          ondispatch = 0;
        }
        break;
        
      case 5: {
          //-- BACK
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            ondispatch      = 0;
          }
        }
        break;
        
      case 4: {
          //-- EXIT
          func_pos        = -4;
          ondispatch      = 0;
        }
        break;
        
      case 7: {
          //-- LIVE THEME RELOAD ON CURRENT STEP
          aparse_startpos = func_pos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;

      case 8: {
          //-- SAVE / VIEW AUTO-SAVED INSTALL LOG ON POST-INSTALL SCREENS
          if (aparse_installpos > 0 && ani_log_has_install_log()) {
            ani_log_show_save_dialog(hWin);
          }
        }
        break;
    }
  }
  
  //-- Collecting Items:
  FILE * fp = fopen(path, "wb");
  
  if (fp != NULL) {
    for (i = 0; i <= group_id; i++) {
      int selidx   = acopt_getselectedindex(opt1, i);
      
      if (selidx != -1) {
        int selindex = acopt_getgroupid(opt1, selidx) + 1;
        snprintf(propkey, 64, "selected.%d=%d\n", i, selindex);
        fwrite(propkey, 1, strlen(propkey), fp);
      }
    }
    
    fclose(fp);
  }
  
  //-- Destroy Window
  aw_destroy(hWin);
  
  //-- Finish
  if (aparse_isback) {
    return NULL;
  }
  
  _FINISHBACK();
  return StringValue(strdup(""));
}

//*
//* menubox
//*
Value * AROMA_MENUBOX(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  
  if (argc < 7) {
    return ErrorAbort(state, "%s() expects more than 7 args, got %d", name, argc);
  }
  else if ((argc - 4) % 3 != 0) {
    return ErrorAbort(state, "%s() expects 4 args + 3 args per items, got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    char vk_path[256];
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    snprintf(vk_path, 256, "%s/%s", AROMA_TMP, args[3]);
    avk_menubox(argc, args, vk_path, can_back, &go_back);
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }
  //-- Variable Def
  int i;
  //-- Init Background
  aui_setbg(args[0]);
  //-- Init Strings
  char path[256];
  char text[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, args[3]);
  snprintf(text, 256, "%s", args[1]);
  //-- Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Draw Navigation Bar
  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }
  
  int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);
  //-- Resize Checkbox Size & Pos
  chkY += txtH + pad;
  chkH -= txtH + pad;
  //-- Create Window
  AWINDOWP hWin   = aw(&aui_win_bg);
  //-- Check Box
  ACONTROLP menu1  = acmenu(hWin, 0, chkY, chkW + (pad * 2), chkH + pad, 6);
  ACONTROLP backbtn = NULL;
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    //-- BACK BUTTON
    backbtn = imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
  char propkey[64];
  
  //-- Populate Checkbox Items
  for (i = 4; i < argc; i += 3) {
    if (strcmp(args[i], "") != 0) {
      acmenu_add(menu1, args[i], args[i + 1], args[i + 2]);
    }
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Dispatch Message
  aw_show_ex(hWin, is_back_request, 0, backbtn);
  /*
    aw_show(hWin);
    if (backbtn != NULL) {
      aw_setfocus(hWin, backbtn);
    }
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6: {
          ondispatch = 0;
        }
        break;
        
      case 5: {
          //-- BACK
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            ondispatch      = 0;
          }
        }
        break;
        
      case 4: {
          //-- EXIT
          func_pos        = -4;
          ondispatch      = 0;
        }
        break;
        
      case 7: {
          //-- LIVE THEME RELOAD ON CURRENT STEP
          aparse_startpos = func_pos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;

      case 8: {
          //-- SAVE / VIEW AUTO-SAVED INSTALL LOG ON POST-INSTALL SCREENS
          if (aparse_installpos > 0 && ani_log_has_install_log()) {
            ani_log_show_save_dialog(hWin);
          }
        }
        break;
    }
  }
  
  int selindex = acmenu_getselectedindex(menu1) + 1;
  snprintf(propkey, 64, "selected=%d\n", selindex);
  //-- Collecting Items:
  FILE * fp = fopen(path, "wb");
  
  if (fp != NULL) {
    fwrite(propkey, 1, strlen(propkey), fp);
    fclose(fp);
  }
  
  //-- Destroy Window
  aw_destroy(hWin);
  
  //-- Finish
  if (aparse_isback) {
    return NULL;
  }
  
  _FINISHBACK();
  return StringValue(strdup(""));
}

//*
//* install
//*
Value * AROMA_INSTALL(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  
  if ((argc != 3) && (argc != 4)) {
    return ErrorAbort(state, "%s() expects 3 or 4 args (title,desc,ico,[finish_info]), got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode() || a_config_only_mode()) {
    if (!a_volkey_mode()) {
      ani_audio_play("ok");
    }
    int vk_ret = avk_run_install(args[0], args[1]);
    _FREEARGS();
    aparse_installpos = func_pos;
    if (a_volkey_install_stopped()) {
      return NULL;
    }
    char retbuf[32];
    snprintf(retbuf, sizeof(retbuf), "%i", vk_ret);
    return StringValue(strdup(retbuf));
  }
  //-- Init Background
  aui_setbg(args[0]);
  //-- Init Strings
  char text[256];                   //-- Text When Installing
  char finish_text[256];            //-- Text After Installing
  snprintf(text, 256, "%s", args[1]);
  
  if (argc == 4) {
    snprintf(finish_text, 256, "%s", args[3]);
  }
  else {
    snprintf(finish_text, 256, "%s", args[1]);
  }
  
  //-- Drawing Data
  int pad         = agdp() * 4;
  int chkW        = agw() - (pad * 2);
  int bntH        = agdp() * 20;
  int chkH        = agh() - ( aui_minY + bntH + (pad * 4));
  int chkY        = aui_minY + pad;
  int btnY        = chkY + chkH + (pad * 2);
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE       = 0;
  int  imgA       = 0;
  int  imgW       = 0;
  int  imgH       = 0;
  int  tifX       = pad * 2;
  int  imgX       = pad;
  int  tifY       = chkY;
  int  imgY       = chkY;
  
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }
  
  int txtH        = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  int txtFH       = ag_txtheight(chkW - ((pad * 2) + imgA), finish_text, 0);
  int tifFY       = tifY;
  
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    
    if (txtFH < imgH) {
      tifFY += (imgH - txtFH) / 2;
      txtFH = imgH;
    }
    
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Finished Text Canvas
  CANVAS cvf;
  ag_canvas(&cvf, agw(), ((txtFH > txtH) ? txtFH : txtH));
  ag_draw_ex(&cvf, &aui_win_bg, 0, 0, 0, imgY, agw(), cvf.h);
  //-- Draw Finished Text
  ag_textf(&cvf, chkW - ((pad * 2) + imgA), tifX + 1, tifFY + 1 - imgY, finish_text,    acfg()->winbg, 0);
  ag_text (&cvf, chkW - ((pad * 2) + imgA), tifX,   tifFY - imgY,   finish_text,    acfg()->winfg, 0);
  //-- Draw Text
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text,    acfg()->winfg, 0);
  //-- Resize Checkbox Size & Pos
  int chkFY  = chkY + (txtFH + pad);
  int chkFH  = chkH - (txtFH + pad);
  chkY      += txtH + pad;
  chkH      -= txtH + pad;
  //-- Release Arguments
  _FREEARGS();
  //-- Start Installer Proccess
  int ret_status = aroma_start_install(
                     &aui_win_bg,
                     0, chkY, chkW + (pad * 2), chkH + pad,
                     pad, btnY, chkW, bntH,
                     &cvf, imgY, chkFY, chkFH + pad
                   );
  //-- Release Finished Canvas
  ag_ccanvas(&cvf);
  //-- Set Installer already Runned
  aparse_installpos = func_pos;
  //-- Installer OK
  snprintf(text, 256, "%i", ret_status);
  //-- Installer Not Return OK
  return StringValue(strdup(text));
}

//*
//* calibtool
//*
Value * AROMA_CALIBTOOL(const char * name, State * state, int argc, Expr * argv[]) {
  /*
  int func_pos = ++aparse_current_position;
  if (func_pos<aparse_startpos){
    return StringValue(strdup(""));
  }
  aw_calibtools(NULL);
  */
  return StringValue(strdup(""));
}

static void aui_ensure_ready(void) {
  if (aui_isbgredraw || aroma_theme_new_request || af_request_font) {
    aui_isbgredraw = 1;
    aui_redraw();
    ag_draw(NULL, &aui_bg, 0, 0);
    ag_sync();
  }
}

//*
//* alert
//*
Value * AROMA_ALERT(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if ((argc < 2) || (argc > 4)) {
    return ErrorAbort(state, "%s() expects 2-4 args (title, text, [icon, ok text]), got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  if (a_volkey_mode()) {
    _INITARGS();
    avk_alert(argc, args);
    _FREEARGS();
    return StringValue(strdup(""));
  }
  aui_ensure_ready();
  //-- Get Arguments
  _INITARGS();
  //-- Show Alert
  aw_alert(
    NULL,
    args[0],
    args[1],
    (argc > 2) ? args[2] : "",
    (argc > 3) ? args[3] : NULL
  );
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* confirm
//*
Value * AROMA_CONFIRM(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if ((argc < 2) || (argc > 5)) {
    return ErrorAbort(state, "%s() expects 2-4 args (title, text, [icon, yes text, no text]), got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  if (a_volkey_mode()) {
    _INITARGS();
    byte res = avk_confirm(argc, args);
    _FREEARGS();
    return StringValue(strdup(res ? "yes" : "no"));
  }
  aui_ensure_ready();
  //-- Get Arguments
  _INITARGS();
  //-- Show Confirm
  byte res = aw_confirm(
               NULL,
               args[0],
               args[1],
               (argc > 2) ? args[2] : "",
               (argc > 3) ? args[3] : NULL,
               (argc > 4) ? args[4] : NULL
             );
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (res) {
    return StringValue(strdup("yes"));
  }
  
  return StringValue(strdup("no"));
}

//*
//* textdialog
//*
Value * AROMA_TEXTDIALOG(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if ((argc < 2) || (argc > 3)) {
    return ErrorAbort(state, "%s() expects 2-3 args (title, text [, ok text]), got %d", name, argc);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  if (a_volkey_mode()) {
    _INITARGS();
    avk_textdialog(argc, args);
    _FREEARGS();
    return StringValue(strdup(""));
  }
  aui_ensure_ready();
  //-- Get Arguments
  _INITARGS();
  //-- Show Text Dialog
  aw_textdialog(
    NULL,
    args[0],
    args[1],
    (argc > 2) ? args[2] : NULL
  );
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* exit
//*
Value * AROMA_EXIT(const char * name, State * state, int argc, Expr * argv[]) {
  fprintf(apipe(), "ui_print\n");
  fprintf(apipe(), "ui_print Exit Installer...\n");
  fprintf(apipe(), "ui_print\n");
  return NULL;
}

//*
//* exit
//*
Value * AROMA_REBOOT(const char * name, State * state, int argc, Expr * argv[]) {
  if ((argc != 1) && (argc != 2)) {
    return ErrorAbort(state, "%s() expects 1 or 2 arg", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  char rtype[32] = {0};
  
  if (argc == 2) {
    snprintf(rtype, 32, "%s", args[1]);
  }
  
  //-- SET REBOOT
  if (strcmp(args[0], "now") == 0) {
    a_reboot(1, rtype);
    _FREEARGS();
    return NULL; //-- Terminate Immediately
  }
  else if (strcmp(args[0], "onfinish") == 0) {
    a_reboot(1, rtype);
  }
  else {
    a_reboot(0, rtype);
  }
  
  //-- Release Arguments
  _FREEARGS();
  return StringValue(strdup(""));
}

//*
//* back
//*
Value * AROMA_BACK(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (number_of_back)", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    int backsize = (byte) max(min(atoi(args[0]), 255), 1);
    int backpos  = aparse_history_pos - backsize;
    
    if (backpos < 0) {
      backpos = 0;
    }
    
    int topos = aparse_history[backpos];
    
    //-- Not Allow Back before Installation Pos
    if (topos <= aparse_installpos) {
      _FREEARGS();
      return StringValue(strdup(""));
    }
    
    //-- Set Back Position
    aparse_startpos = topos;
    aparse_backpos  = 0;
    aparse_isback   = 1;
    //-- Release Arguments
    _FREEARGS();
  }
  else {
    //-- Release Arguments
    _FREEARGS();
    return StringValue(strdup(""));
  }
  
  return NULL;
}
//*
//* Get Position
//*
Value * AROMA_GOLABEL(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  char pos[16];
  snprintf(pos, 16, "%i", func_pos);
  
  if (argc == 1) {
    //-- Save to Variable
    _INITARGS();
    
    if (strcmp(args[0], "") != 0) {
      aui_setvar(args[0], pos);
    }
    
    _FREEARGS();
  }
  
  return StringValue(strdup(pos));
}
//*
//* back
//*
Value * AROMA_GOTO(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (go_to_position)", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  int gotopos = 0;
  char * buf  = aui_getvar(args[0]);
  
  if (buf != NULL) {
    gotopos = (byte) max(min(atoi(buf), 255), 0);
    free(buf);
  }
  
  if (gotopos == 0) {
    gotopos = (byte) max(min(atoi(args[0]), 255), 0);
  }
  
  _FREEARGS();
  
  if (gotopos > 0) {
    if (aparse_installpos > gotopos) {
      /* Reset Installation Position */
      aparse_installpos = 0;
    }
    
    aparse_startpos = gotopos;
    aparse_backpos  = 0;
    aparse_isback   = 1;
    return NULL;
  }
  
  return StringValue(strdup(""));
}

//*
//* getdisksize, getdiskfree, getdiskusedpercent
//*
Value * AROMA_GETPART(const char * name, State * state, int argc, Expr * argv[]) {
  byte ispercent = 0;
  
  if (strcmp(name, "getdiskusedpercent") == 0) {
    if (argc != 1) {
      return ErrorAbort(state, "%s() expects 1 args (mountpoint), got %d", name, argc);
    }
    
    ispercent = 1;
  }
  else if ((argc != 1) && (argc != 2)) {
    return ErrorAbort(state, "%s() expects 1 or 2 args (mountpoint [, unit(b,k,m)]), got %d", name, argc);
  }
  
  char retstr[64];
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Get & Set mounted
  unsigned long ret = 0;
  byte valid = 0;
  byte mtd = ismounted(args[0]);
  
  if (!mtd) {
    const char * mount_bins[] = {"/sbin/mount", "/system/bin/mount", "/bin/mount", "/vendor/bin/mount"};
    const char * mbin = mount_bins[0];
    int bi;
    for (bi = 0; bi < 4; bi++) {
      if (file_exists(mount_bins[bi])) {
        mbin = mount_bins[bi];
        break;
      }
    }
    alib_exec((char *) mbin, args[0]);
    
    if (!ismounted(args[0])) {
      _FREEARGS();
      goto done;
    }
  }
  
  int division = 1024 * 1024;
  
  //-- Set UNIT
  if ((ispercent == 0) && (argc == 2)) {
    if (args[1][0] == 'k') {
      division = 1024;
    }
    else if (args[1][0] == 'm') {
      division = 1024 * 1024;
    }
    else if (args[1][0] == 'b') {
      division = 1;
    }
  }
  
  //-- Calculating
  if (ispercent) {
    int pret = alib_diskusage(args[0]);
    
    if (pret >= 0) {
      valid   = 1;
      ret     = pret;
    }
  }
  else if (strcmp(name, "getdisksize") == 0) {
    if (alib_disksize(args[0], &ret, division)) {
      valid = 1;
    }
  }
  else {
    if (alib_diskfree(args[0], &ret, division)) {
      valid = 1;
    }
  }
  
  //-- Unmount if previous was unmounted
  if (!mtd) {
    const char * umount_bins[] = {"/sbin/umount", "/system/bin/umount", "/bin/umount", "/vendor/bin/umount"};
    const char * ubin = umount_bins[0];
    int bi;
    for (bi = 0; bi < 4; bi++) {
      if (file_exists(umount_bins[bi])) {
        ubin = umount_bins[bi];
        break;
      }
    }
    alib_exec((char *) ubin, args[0]);
  }
  
  //-- Release Arguments
  _FREEARGS();
done:

  //-- Finish
  if (valid) {
    snprintf(retstr, 64, "%lu", ret);
  }
  else {
    snprintf(retstr, 64, "-1");
  }
  
  return StringValue(strdup(retstr));
}

//*
//* exit
//*
Value * AROMA_EXEC(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc < 1) {
    return ErrorAbort(state, "%s() expects at least 1 arg", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  int exec_status = -1;
  char status_str[16];
  snprintf(status_str, 16, "-1");
  //-- Get Arguments
  _INITARGS();
  //-- Init Executable
  char path[256];
  byte isremoveexec = 0;
  
  if (strcmp(name, "zipexec") == 0) {
    isremoveexec    = 1;
    snprintf(path, 256, "%s/exec_tmp", AROMA_TMP);
    int res = az_extract(args[0], path);
    
    if (res == 0) {
      _FREEARGS();
      goto done;
    }
  }
  else if (strcmp(name, "resexec") == 0) {
    char zpath[256];
    isremoveexec    = 1;
    snprintf(path, 256, "%s/exec_tmp", AROMA_TMP);
    snprintf(zpath, 256, "%s/%s", AROMA_DIR, args[0]);
    int res = az_extract(zpath, path);
    
    if (res == 0) {
      _FREEARGS();
      goto done;
    }
  }
  else {
    /* On booted Android (BOOTMODE=1), /sbin/sh does not exist; fall back to /system/bin/sh */
    if (strcmp(args[0], "/sbin/sh") == 0 && access("/sbin/sh", X_OK) != 0 && access("/system/bin/sh", X_OK) == 0) {
      snprintf(path, 256, "/system/bin/sh");
    }
    else {
      snprintf(path, 256, "%s", args[0]);
    }
  }
  
  //-- Init Exec CMD & Arguments (rewrite /tmp/aroma/ prefix to runtime AROMA_TMP if different)
  int i         = 0;
  char ** args2  = malloc(sizeof(char *) * (argc + 1));
  char ** arg_dups = calloc((size_t) argc, sizeof(char *));
  args2[0]      = path;
  
  for (i = 1; i < argc; i++) {
    if (strcmp(AROMA_TMP, "/tmp/aroma") != 0 && strncmp(args[i], "/tmp/aroma/", 11) == 0) {
      size_t nlen = strlen(AROMA_TMP) + strlen(args[i] + 10) + 1;
      arg_dups[i] = (char *) malloc(nlen);
      if (arg_dups[i]) {
        snprintf(arg_dups[i], nlen, "%s%s", AROMA_TMP, args[i] + 10);
        args2[i] = arg_dups[i];
      }
      else {
        args2[i] = args[i];
      }
    }
    else {
      args2[i] = args[i];
    }
  }
  
  args2[argc]   = NULL;
  //-- Init PIPE
  int pipefd[2];
  pipe(pipefd);
  //-- FORK & RUN
  pid_t pid = fork();
  
  if (pid == 0) {
    setenv("UPDATE_PACKAGE", getArgv(1), 1);
    setenv("AROMA_TMP", AROMA_TMP, 1);
    setenv("AROMA_VERSION", AROMA_VERSION, 1);
    setenv("AROMA_BUILD", AROMA_BUILD, 1);
    setenv("AROMA_BUILD_CN", AROMA_BUILD_CN, 1);
    setenv("AROMA_NAME", AROMA_NAME, 1);
    setenv("AROMA_COPY", AROMA_COPY, 1);
    dup2(pipefd[1], STDOUT_FILENO);
    dup2(pipefd[1], STDERR_FILENO);
    close(pipefd[0]);
    execv(args2[0], args2);
    _exit(-1);
  }
  
  close(pipefd[1]);
  //-- BUFFER INTO VAR
  aui_setvar("exec_buffer", "");
  char  buf[1024];
  FILE * fc = fdopen(pipefd[0], "r");
  
  while (fgets(buf, sizeof(buf), fc) != NULL) {
    aui_appendvar("exec_buffer", buf);
  }
  
  fclose(fc);
  //-- Get Return Status
  waitpid(pid, &exec_status, 0);
  int exec_rc = WIFEXITED(exec_status) ? WEXITSTATUS(exec_status) : -1;
  snprintf(status_str, 16, "%i", exec_rc);

  //-- Record exec command, exit status, and output in ANI session log
  {
    char cmdline[512];
    size_t pos = (size_t) snprintf(cmdline, sizeof(cmdline), "%s(", name);
    for (i = 0; i < argc && pos + 4 < sizeof(cmdline); i++) {
      pos += (size_t) snprintf(cmdline + pos, sizeof(cmdline) - pos, "%s%s", (i > 0) ? " " : "", args2[i] ? args2[i] : "");
    }
    snprintf(cmdline + pos, sizeof(cmdline) - pos, ") -> exit %d", exec_rc);
    ani_log_append_session("EXEC", cmdline);
    char * ebuf = aui_getvar("exec_buffer");
    if (ebuf && ebuf[0]) {
      if (strlen(ebuf) <= 16384) {
        ani_log_append_session("EXEC_OUT", ebuf);
      }
      else {
        char trunc[512];
        snprintf(trunc, sizeof(trunc), "%.450s\n... (truncated, %zu bytes total)", ebuf, strlen(ebuf));
        ani_log_append_session("EXEC_OUT", trunc);
      }
    }
  }
  for (i = 1; i < argc; i++) {
    free(arg_dups[i]);
  }
  free(arg_dups);
  free(args2);
  
  if (isremoveexec) {
    unlink(path);
  }
  
  //-- Release Arguments
  _FREEARGS();
done:
  //-- Return
  return StringValue(strdup(status_str));
}


//*
//* loadlang
//*
void aui_langloadsave(char * dest, int max, char * key) {
  char * val = alang_get(key);
  
  if (val != NULL) {
    snprintf(dest, max, "%s", val);
  }
}
Value * AROMA_LOADLANG(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (language_file)", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Load Language Data
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_DIR, args[0]);
  byte res = alang_load(path);
  
  //-- Replace Text
  if (res) {
    acfg_reset_text();
    aui_langloadsave(acfg()->text_ok, 64, "text_ok");
    aui_langloadsave(acfg()->text_next, 64, "text_next");
    aui_langloadsave(acfg()->text_back, 64, "text_back");
    aui_langloadsave(acfg()->text_yes, 64, "text_yes");
    aui_langloadsave(acfg()->text_no, 64, "text_no");
    aui_langloadsave(acfg()->text_about, 64, "text_about");
    aui_langloadsave(acfg()->text_calibrating, 64, "text_calibrating");
    aui_langloadsave(acfg()->text_quit, 64, "text_quit");
    aui_langloadsave(acfg()->text_quit_msg, 128, "text_quit_msg");
  }
  
  _FREEARGS();
  return StringValue(strdup(res ? "1" : ""));
}

//*
//* lang
//*
Value * AROMA_LANG(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (words_key)", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  char * out = alang_get(args[0]);
  _FREEARGS();
  return StringValue(strdup((out == NULL) ? "" : out));
}

static void aui_strip_cr(char * s) {
  if (!s) return;
  char * r = s;
  char * w = s;
  while (*r) {
    if (*r != '\r') {
      *w++ = *r;
    }
    r++;
  }
  *w = '\0';
}

Value * AROMA_INCLUDE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (include file path in aroma dir), got %d", name, argc);
  }
  
  int func_pos = ++aparse_current_position;
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Create Path Into Resource Dir
  char fname[256];
  snprintf(fname, 256, "%s", args[0]);
  _FREEARGS();
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_DIR, fname);
  byte show_log = (func_pos > aparse_startpos);
  
  if (show_log) {
    LOGS("# INCLUDE SCRIPT (%s)\n", fname);
  }
  
  //-- Read From Zip
  AZMEM script_installer;
  
  if (!az_readmem(&script_installer, path, 0)) {
    return ErrorAbort(state, "%s() File to include %s not found", name, fname);
  }
  
  char * script_data = script_installer.data;
  
  if (script_installer.sz > 3) {
    //-- Check UTF-8 File Header
    if ((script_data[0] == 0xEF) &&
        (script_data[1] == 0xBB) &&
        (script_data[2] == 0xBF)) {
      script_data += 3;
      
      if (show_log) {
        LOGS("  + %s was UTF-8\n", fname);
      }
    }
  }
  
  //-- PARSE CONFIG SCRIPT
  aui_strip_cr(script_data);
  Expr * root;
  int error_count = 0;
  yy_scan_string(script_data);
  int error = yyparse(&root, &error_count);
  
  if (error != 0 || error_count > 0) {
    free(script_installer.data);
    return ErrorAbort(state, "SYNTAX ERROR in %s on line %d col %d", fname, yyErrLine(), yyErrCol());
  }
  
  //-- EVALUATE CONFIG SCRIPT
  State state_new;
  state_new.cookie = NULL;
  state_new.script = script_data;
  state_new.errmsg = NULL;
  char * result = Evaluate(&state_new, root);
  //-- CLEANUP & ERROR HANDLER
  free(script_installer.data);
  
  if (result == NULL) {
    if (state_new.errmsg == NULL) {
      return NULL;
    }
    
    ErrorAbort(state, "%s", state_new.errmsg);
    free(state_new.errmsg);
    return NULL;
  }
  
  return StringValue(result);
}

Value * AROMA_EVAL(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (Script to execute), got %d", name, argc);
  }
  
  int func_pos = ++aparse_current_position;
  //-- This is Busy Function
  ag_setbusy();
  byte show_log = (func_pos > aparse_startpos);
  
  if (show_log) {
    LOGS("# EVAL SCRIPT\n");
  }
  
  //-- Get Arguments
  _INITARGS();
  char * script_data = args[0];
  
  if (strlen(script_data) > 3) {
    //-- Check UTF-8 File Header
    if ((script_data[0] == 0xEF) &&
        (script_data[1] == 0xBB) &&
        (script_data[2] == 0xBF)) {
      script_data += 3;
      
      if (show_log) {
        LOGS("  + EVAL SCRIPT was UTF-8\n");
      }
    }
  }
  
  //-- PARSE CONFIG SCRIPT
  aui_strip_cr(script_data);
  Expr * root;
  int error_count = 0;
  yy_scan_string(script_data);
  int error = yyparse(&root, &error_count);
  
  if (error != 0 || error_count > 0) {
    _FREEARGS();
    return ErrorAbort(state, "SYNTAX ERROR in EVAL on line %d col %d", yyErrLine(), yyErrCol());
  }
  
  //-- EVALUATE CONFIG SCRIPT
  State state_new;
  state_new.cookie = NULL;
  state_new.script = script_data;
  state_new.errmsg = NULL;
  char * result = Evaluate(&state_new, root);
  //-- CLEANUP & ERROR HANDLER
  _FREEARGS();
  
  if (result == NULL) {
    if (state_new.errmsg == NULL) {
      return NULL;
    }
    
    ErrorAbort(state, "%s", state_new.errmsg);
    free(state_new.errmsg);
    return NULL;
  }
  
  return StringValue(result);
}

//*
//* is_volkey
//*
Value * AROMA_IS_VOLKEY(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 0) {
    return ErrorAbort(state, "%s() expects 0 args, got %d", name, argc);
  }
  return StringValue(strdup(a_volkey_mode() ? "1" : "0"));
}

//*
//* accent
//*
Value * AROMA_ACCENT(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (preset or #RRGGBB), got %d", name, argc);
  }
  ag_setbusy();
  _INITARGS();
  if (!aroma_has_user_accent) {
    snprintf(aroma_user_accent, sizeof(aroma_user_accent), "%s", (args[0] && args[0][0]) ? args[0] : "default");
    aroma_accent_dirty = 1;
    aroma_theme_new_request = 1;
    aui_isbgredraw = 1;
  }
  _FREEARGS();
  return StringValue(strdup(""));
}

//*
//* slider(title, desc, ico, propfile, key, min, max, step, default [, unit])
//*
Value * AROMA_SLIDER(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();

  if (argc != 9 && argc != 10) {
    return ErrorAbort(state, "%s() expects 9 or 10 args (title,desc,ico,propfile,key,min,max,step,default[,unit]), got %d", name, argc);
  }

  ag_setbusy();
  _INITARGS();
  if (a_volkey_mode()) {
    char vk_path[256];
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    snprintf(vk_path, sizeof(vk_path), "%s/%s", AROMA_TMP, args[3]);
    avk_slider(argc, args, vk_path, can_back, &go_back);
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }

  aui_setbg(args[0]);
  char path[256];
  char text[512];
  char key[64];
  char unit[32] = {0};
  snprintf(path, sizeof(path), "%s/%s", AROMA_TMP, args[3]);
  snprintf(text, sizeof(text), "%s", args[1]);
  snprintf(key,  sizeof(key),  "%s", args[4]);
  int min_v  = atoi(args[5]);
  int max_v  = atoi(args[6]);
  int step_v = atoi(args[7]);
  int def_v  = atoi(args[8]);
  if (step_v < 1) step_v = 1;
  if (argc == 10 && args[9]) {
    snprintf(unit, sizeof(unit), "%s", args[9]);
  }

  /* Restore previously saved value on Back */
  char * saved = aui_parseprop(path, key);
  if (saved != NULL) {
    def_v = atoi(saved);
    free(saved);
  }

  int pad  = agdp() * 4;
  int chkW = agw() - (pad * 2);
  int bntH = agdp() * 20;
  int chkH = agh() - (aui_minY + bntH + (pad * 4));
  int chkY = aui_minY + pad;
  int btnY = chkY + chkH + (pad * 2);

  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));

  PNGCANVAS ap;
  byte imgE = 0;
  int  imgA = 0, imgW = 0, imgH = 0;
  int  tifX = pad * 2, imgX = pad;
  int  tifY = chkY, imgY = chkY;
  if (apng_load(&ap, args[2])) {
    imgE  = 1;
    imgW  = min(ap.w, agdp() * 30);
    imgH  = min(ap.h, agdp() * 30);
    imgA  = imgW;
    tifX += imgA;
  }

  int txtH = ag_txtheight(chkW - ((pad * 2) + imgA), text, 0);
  if (imgE) {
    if (txtH < imgH) {
      tifY += (imgH - txtH) / 2;
      txtH = imgH;
    }
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }

  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, text, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, text, acfg()->winfg, 0);

  chkY += txtH + (pad * 2);
  chkH -= txtH + (pad * 2);

  AWINDOWP hWin = aw(&aui_win_bg);

  /* Vertically center slider card + [-]/[+] fine-tune row */
  int cardH   = ag_fontheight(1) + ag_fontheight(0) + (agdp() * 34);
  int stepBtnH = agdp() * 22;
  int totalH  = cardH + pad + stepBtnH;
  int startY  = chkY + max(0, (chkH - totalH) / 3);

  ACONTROLP sld = acslider(hWin, pad, startY, chkW, cardH, min_v, max_v, step_v, def_v, unit);

  char minus_lbl[32], plus_lbl[32];
  snprintf(minus_lbl, sizeof(minus_lbl), "- %d", step_v);
  snprintf(plus_lbl,  sizeof(plus_lbl),  "+ %d", step_v);
  int halfW = (chkW - pad) / 2;
  int stepBtnY = startY + cardH + pad;
  acbutton(hWin, pad,               stepBtnY, halfW, stepBtnH, minus_lbl, 0, 31);
  acbutton(hWin, pad + halfW + pad, stepBtnY, halfW, stepBtnH, plus_lbl,  0, 32);

  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;

  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);

  _FREEARGS();
  aw_show_ex(hWin, is_back_request, 0, menubtn);

  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 31:
        acslider_step(sld, -1);
        aw_draw(hWin);
        break;
      case 32:
        acslider_step(sld, 1);
        aw_draw(hWin);
        break;
      case 6:
        ondispatch = 0;
        break;
      case 5: {
        if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
          aparse_startpos = aparse_backpos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
      } break;
      case 4:
        func_pos   = -4;
        ondispatch = 0;
        break;
      case 7:
        aparse_startpos = func_pos;
        aparse_backpos  = 0;
        aparse_isback   = 1;
        ondispatch      = 0;
        break;
    }
  }

  int final_val = acslider_getvalue(sld);
  char valbuf[32];
  snprintf(valbuf, sizeof(valbuf), "%d", final_val);
  aui_set_prop_key(path, key, valbuf);

  aw_destroy(hWin);

  if (aparse_isback) {
    return NULL;
  }

  _FINISHBACK();
  return StringValue(strdup(valbuf));
}

//*
//* inputbox(title, desc, ico, propfile, key [, default [, max_len]])
//* Native Touch QWERTY + Symbol Keyboard prompt (shares ANF's afm_input_dialog_ex).
//* - Touch GUI (BOOTMODE=0): Opens full-screen modal keyboard on themed backdrop,
//*   writes <key>=<value> into $AROMA_TMP/<propfile>, and returns the entered string.
//*   Pressing Back/Cancel navigates back cleanly if possible (else returns "").
//* - VolKey Mode (BOOTMODE=1): Never blocks on touch; applies AROMA_PRESET or default_val.
//*
Value * AROMA_INPUTBOX(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();

  if (argc < 5 || argc > 7) {
    return ErrorAbort(state, "%s() expects 5 to 7 args (title,desc,ico,propfile,key[,default[,max_len]]), got %d", name, argc);
  }

  ag_setbusy();
  _INITARGS();
  char path[256];
  char title[128];
  char desc[512];
  char ico[128];
  char key[64];
  char initial[512];
  snprintf(title,   sizeof(title),   "%s", args[0]);
  snprintf(desc,    sizeof(desc),    "%s", args[1]);
  snprintf(ico,     sizeof(ico),     "%s", args[2]);
  snprintf(path,    sizeof(path),    "%s/%s", AROMA_TMP, args[3]);
  snprintf(key,     sizeof(key),     "%s", args[4]);
  snprintf(initial, sizeof(initial), "%s", (argc >= 6 && args[5]) ? args[5] : "");
  int max_len = (argc >= 7 && args[6]) ? atoi(args[6]) : 255;
  if (max_len <= 0 || max_len > 511) max_len = 255;

  if (a_volkey_mode()) {
    char vk_val[512];
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    avk_inputbox(argc, args, path, can_back, &go_back, vk_val, sizeof(vk_val));
    _FREEARGS();
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(vk_val));
  }

  /* Restore previously saved value on Back / retry if non-empty */
  char * saved = aui_parseprop(path, key);
  if (saved != NULL) {
    if (saved[0] != '\0') {
      snprintf(initial, sizeof(initial), "%s", saved);
    }
    free(saved);
  }

  /* Render clean themed wizard backdrop behind the modal Touch Keyboard */
  aui_setbg(title);
  ag_draw(NULL, &aui_win_bg, 0, 0);
  ag_sync();
  _FREEARGS();

  char out_buf[512];
  memset(out_buf, 0, sizeof(out_buf));
  byte ok = afm_input_dialog_ex(NULL, title, desc, initial, out_buf, sizeof(out_buf), max_len);

  if (!ok) {
    if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup(""));
  }

  aui_set_prop_key(path, key, out_buf);
  _FINISHBACK();
  return StringValue(strdup(out_buf));
}

static void aui_append_prop_summary(char * out, size_t out_sz, const char * fname) {
  char full[384];
  snprintf(full, sizeof(full), "%s/%s", AROMA_TMP, fname);
  FILE * fp = fopen(full, "rb");
  if (!fp) return;

  size_t cur = strlen(out);
  int added_hdr = 0;
  char line[512];
  while (fgets(line, sizeof(line), fp) != NULL && cur + 96 < out_sz) {
    char * nl = strpbrk(line, "\r\n");
    if (nl) *nl = '\0';
    if (line[0] == '\0' || line[0] == '#') continue;
    char * eq = strchr(line, '=');
    if (!eq) continue;
    *eq = '\0';
    const char * k = line;
    const char * v = eq + 1;
    if (!added_hdr) {
      cur += (size_t) snprintf(out + cur, out_sz - cur, "<b>%s</b>\n", fname);
      added_hdr = 1;
    }
    if (strstr(k, "superkey") || strstr(k, "password") || strstr(k, "secret")) {
      cur += (size_t) snprintf(out + cur, out_sz - cur, "  • %s: <i>(masked)</i>\n", k);
    } else {
      cur += (size_t) snprintf(out + cur, out_sz - cur, "  • %s: <b>%s</b>\n", k, v[0] ? v : "(empty)");
    }
  }
  if (added_hdr && cur + 2 < out_sz) {
    cur += (size_t) snprintf(out + cur, out_sz - cur, "\n");
  }
  fclose(fp);
}

//*
//* summary(title, desc, ico [, propfiles])
//* Pre-flash Material 3 review screen summarizing semicolon-separated .prop files (or "*" for all).
//*
Value * AROMA_SUMMARY(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();
  if (argc != 3 && argc != 4) {
    return ErrorAbort(state, "%s() expects 3 or 4 args (title,desc,ico[,propfiles]), got %d", name, argc);
  }

  ag_setbusy();
  _INITARGS();
  char title[128], desc[512], ico[128], spec[512];
  snprintf(title, sizeof(title), "%s", args[0]);
  snprintf(desc,  sizeof(desc),  "%s", args[1]);
  snprintf(ico,   sizeof(ico),   "%s", args[2]);
  snprintf(spec,  sizeof(spec),  "%s", (argc == 4 && args[3] && args[3][0]) ? args[3] : "*");
  _FREEARGS();

  char * body = (char *) calloc(1, 16384);
  if (!body) return StringValue(strdup(""));

  if (strcmp(spec, "*") == 0) {
    DIR * d = opendir(AROMA_TMP);
    if (d) {
      struct dirent * ent;
      while ((ent = readdir(d)) != NULL) {
        const char * fn = ent->d_name;
        size_t fl = strlen(fn);
        if (fl < 6 || strcmp(fn + fl - 5, ".prop") != 0) continue;
        if (strcmp(fn, "env.prop") == 0 || strcmp(fn, "probe.prop") == 0 ||
            strcmp(fn, "scan.prop") == 0 || strcmp(fn, "manifest.prop") == 0) continue;
        aui_append_prop_summary(body, 16384, fn);
      }
      closedir(d);
    }
  } else {
    char * p = spec;
    while (*p) {
      char * sep = strchr(p, ';');
      if (sep) *sep = '\0';
      if (*p) aui_append_prop_summary(body, 16384, p);
      if (!sep) break;
      p = sep + 1;
    }
  }
  if (body[0] == '\0') {
    snprintf(body, 16384, "<i>No saved configuration entries found yet.</i>\n");
  }

  if (a_volkey_mode()) {
    byte can_back = ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) ? 1 : 0;
    byte go_back = 0;
    avk_summary(title, desc, body, can_back, &go_back);
    free(body);
    if (go_back && can_back) {
      aparse_startpos = aparse_backpos;
      aparse_backpos  = 0;
      aparse_isback   = 1;
      return NULL;
    }
    _FINISHBACK();
    return StringValue(strdup("1"));
  }

  aui_setbg(title);
  int pad  = agdp() * 4;
  int chkW = agw() - (pad * 2);
  int bntH = agdp() * 20;
  int chkH = agh() - (aui_minY + bntH + (pad * 4));
  int chkY = aui_minY + pad;
  int btnY = chkY + chkH + (pad * 2);

  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));

  PNGCANVAS ap;
  byte imgE = 0;
  int imgA = 0, imgW = 0, imgH = 0;
  int tifX = pad * 2, imgX = pad;
  int tifY = chkY, imgY = chkY;
  if (apng_load(&ap, ico)) {
    imgE = 1;
    imgW = min(ap.w, agdp() * 30);
    imgH = min(ap.h, agdp() * 30);
    imgA = imgW;
    tifX += imgA;
  }
  int txtH = ag_txtheight(chkW - ((pad * 2) + imgA), desc, 0);
  if (imgE) {
    if (txtH < imgH) { tifY += (imgH - txtH) / 2; txtH = imgH; }
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, desc, acfg()->winbg, 0);
  ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, desc, acfg()->winfg, 0);

  chkY += txtH + pad;
  chkH -= txtH + pad;

  AWINDOWP hWin = aw(&aui_win_bg);
  actext(hWin, pad, chkY, chkW, chkH, body, 0);

  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY      = btnY - agdp() * 2;
  if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
  ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);

  aw_show_ex(hWin, is_back_request, 0, menubtn);
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6: ondispatch = 0; break;
      case 5:
        if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
          aparse_startpos = aparse_backpos;
          aparse_backpos  = 0;
          aparse_isback   = 1;
          ondispatch      = 0;
        }
        break;
      case 4: func_pos = -4; ondispatch = 0; break;
      case 7:
        aparse_startpos = func_pos;
        aparse_backpos  = 0;
        aparse_isback   = 1;
        ondispatch      = 0;
        break;
    }
  }
  aw_destroy(hWin);
  free(body);
  if (aparse_isback) return NULL;
  _FINISHBACK();
  return StringValue(strdup("1"));
}

//*
//* preset_save([name]) / preset_load([name])
//* 1-tap .anipreset export & reload (100% compatible with BOOTMODE=1 --preset).
//*
Value * AROMA_PRESET_SAVE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) return ErrorAbort(state, "%s() expects 0 or 1 arg ([name]), got %d", name, argc);
  char pname[128] = "default";
  if (argc == 1) {
    char * s = Evaluate(state, argv[0]);
    if (s) { snprintf(pname, sizeof(pname), "%s", s); free(s); }
  }
  int n = ani_preset_save(pname, NULL, 0);
  return StringValue(strdup((n >= 0) ? "1" : "0"));
}

Value * AROMA_PRESET_LOAD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) return ErrorAbort(state, "%s() expects 0 or 1 arg ([name]), got %d", name, argc);
  char pname[128] = "default";
  if (argc == 1) {
    char * s = Evaluate(state, argv[0]);
    if (s) { snprintf(pname, sizeof(pname), "%s", s); free(s); }
  }
  int n = ani_preset_load(pname, NULL, 0);
  return StringValue(strdup((n > 0) ? "1" : "0"));
}

//*
//* live_appearance(mode, title, desc, ico)
//* mode: "theme" | "accent" | "font" | "transition"
//* Full wizard screen where tapping ANY item previews & applies it LIVE without leaving the screen!
//*
Value * AROMA_LIVE_APPEARANCE(const char * name, State * state, int argc, Expr * argv[]) {
  _INITBACK();

  if (argc != 4) {
    return ErrorAbort(state, "%s() expects 4 args (mode,title,desc,ico), got %d", name, argc);
  }

  ag_setbusy();
  _INITARGS();
  char mode[32], title_s[128], desc_s[512], ico_s[128];
  snprintf(mode,    sizeof(mode),    "%s", args[0]);
  snprintf(title_s, sizeof(title_s), "%s", args[1]);
  snprintf(desc_s,  sizeof(desc_s),  "%s", args[2]);
  snprintf(ico_s,   sizeof(ico_s),   "%s", args[3]);
  _FREEARGS();

  if (a_volkey_mode()) {
    avk_printf("  [Appearance: %s] Skipped in headless Volume Key mode.", mode);
    _FINISHBACK();
    return StringValue(strdup(""));
  }

  static const struct { const char * id; const char * t; const char * d; } themes[] = {
    { "amoled",      "AMOLED Modern", "Pure OLED Black & Material 3 You Surfaces" },
    { "blacknwhite", "Black & White", "High-Contrast Monochrome by Miustone" },
    { "ics",         "ICS Theme",     "Ice Cream Sandwich by DemonWav & amarullz" },
    { "miui4",       "MIUI 4 Theme",  "MIUI 4/ICS by amarullz & Lennox" },
    { "miui",        "MIUI Theme",    "Classic MIUI by mickey-r & amarullz" },
    { "touchwiz",    "TouchWiz",      "TouchWiz by titanic_fanatic" },
    { "franzyroy",   "Franzyroy",     "Franzyroy by franzyroy" },
    { "",            "Generic",       "Unthemed Classic AROMA" }
  };
  static const struct { const char * id; const char * t; const char * d; } accents[] = {
    { "default", "Theme Default",    "Use the active theme's native highlight colors" },
    { "blue",    "Pixel Blue",       "#3B82F6 — Modern Material You Blue" },
    { "emerald", "Emerald Green",    "#10B981 — Vibrant Material Emerald" },
    { "violet",  "Electric Violet",  "#8B5CF6 — Deep Material You Purple" },
    { "crimson", "Crimson Red",      "#EF4444 — Bold Red Accent" },
    { "amber",   "Warm Amber",       "#F59E0B — Golden Amber Highlight" },
    { "cyan",    "Ice Cyan",         "#06B6D4 — Cool Cyan Highlight" },
    { "mono",    "Monochrome White", "#EAEAEA — Crisp High-Contrast Silver/White" }
  };
  static const struct { const char * id; const char * f; const char * t; const char * d; } fonts[] = {
    { "googlesans",      "GoogleSans-Regular.ttf",      "Google Sans",       "Official Android geometric sans (Default)" },
    { "roboto",          "Roboto-Regular.ttf",          "Roboto",            "Classic Android system sans-serif" },
    { "inter",           "Inter-Regular.ttf",           "Inter",             "Clean high-legibility modern UI font" },
    { "plusjakartasans", "PlusJakartaSans-Regular.ttf", "Plus Jakarta Sans", "Contemporary rounded geometric sans" },
    { "outfit",          "Outfit-Regular.ttf",          "Outfit",            "Minimalist geometric sans-serif" },
    { "ubuntu",          "Ubuntu-Regular.ttf",          "Ubuntu",            "Distinctive humanist sans-serif" },
    { "jetbrainsmono",   "JetBrainsMono-Regular.ttf",   "JetBrains Mono",    "Developer monospace typeface" }
  };
  static const struct { const char * id; const char * t; const char * d; } trans[] = {
    { "fade",  "Fade",           "Ultra-clean 60-120Hz smooth crossfade (Default)" },
    { "slide", "Slide",          "Classic smooth horizontal slide" },
    { "stack", "Stack",          "Depth card stack with scale & overlay" },
    { "zoom",  "Zoom",           "Modern Material-style zoom & fade transition" },
    { "none",  "None (Instant)", "Disable animations for instant screen switching" }
  };

  int saved_scroll = 0;
  byte first_draw = 1;
  byte stay_on_step = 1;

  while (stay_on_step) {
    aui_sync_theme_and_font();
    aui_setbg(title_s);

    int pad  = agdp() * 4;
    int chkW = agw() - (pad * 2);
    int bntH = agdp() * 20;
    int chkH = agh() - (aui_minY + bntH + (pad * 4));
    int chkY = aui_minY + pad;
    int btnY = chkY + chkH + (pad * 2);
    aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));

    PNGCANVAS ap;
    byte imgE = 0;
    int imgA = 0, imgW = 0, imgH = 0;
    int tifX = pad * 2, imgX = pad;
    int tifY = chkY, imgY = chkY;
    if (apng_load(&ap, ico_s)) {
      imgE = 1;
      imgW = min(ap.w, agdp() * 30);
      imgH = min(ap.h, agdp() * 30);
      imgA = imgW;
      tifX += imgA;
    }
    int txtH = ag_txtheight(chkW - ((pad * 2) + imgA), desc_s, 0);
    if (imgE) {
      if (txtH < imgH) {
        tifY += (imgH - txtH) / 2;
        txtH = imgH;
      }
      apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
      apng_close(&ap);
    }
    ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, desc_s, acfg()->winbg, 0);
    ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, desc_s, acfg()->winfg, 0);

    chkY += txtH + pad;
    chkH -= txtH + pad;

    AWINDOWP hWin = aw(&aui_win_bg);
    ACONTROLP menu1 = acmenu(hWin, 0, chkY, chkW + (pad * 2), chkH + pad, 60);

    const char * map_ids[16];
    const char * map_files[16];
    int cnt = 0;
    int active_idx = -1;
    int i;
    if (strcmp(mode, "theme") == 0) {
      for (i = 0; i < (int)(sizeof(themes) / sizeof(themes[0])); i++) {
        if (!aui_theme_exists(themes[i].id)) continue;
        char tbuf[128];
        if (strcmp(acfg()->themename, themes[i].id) == 0) {
          snprintf(tbuf, sizeof(tbuf), "<b>%s  • Active</b>", themes[i].t);
          active_idx = cnt;
        }
        else {
          snprintf(tbuf, sizeof(tbuf), "%s", themes[i].t);
        }
        acmenu_add(menu1, tbuf, (char *) themes[i].d, "");
        map_ids[cnt++] = themes[i].id;
      }
    }
    else if (strcmp(mode, "accent") == 0) {
      const char * cur = aui_get_user_accent();
      for (i = 0; i < (int)(sizeof(accents) / sizeof(accents[0])); i++) {
        char tbuf[128];
        if (cur && strcmp(cur, accents[i].id) == 0) {
          snprintf(tbuf, sizeof(tbuf), "<b>%s  • Active</b>", accents[i].t);
          active_idx = cnt;
        }
        else {
          snprintf(tbuf, sizeof(tbuf), "%s", accents[i].t);
        }
        acmenu_add(menu1, tbuf, (char *) accents[i].d, "");
        map_ids[cnt++] = accents[i].id;
      }
    }
    else if (strcmp(mode, "font") == 0) {
      const char * cur = aui_get_user_font();
      for (i = 0; i < (int)(sizeof(fonts) / sizeof(fonts[0])); i++) {
        if (!aui_font_exists(fonts[i].f)) continue;
        char tbuf[128];
        if (cur && strcmp(cur, fonts[i].id) == 0) {
          snprintf(tbuf, sizeof(tbuf), "<b>%s  • Active</b>", fonts[i].t);
          active_idx = cnt;
        }
        else {
          snprintf(tbuf, sizeof(tbuf), "%s", fonts[i].t);
        }
        acmenu_add(menu1, tbuf, (char *) fonts[i].d, "");
        map_ids[cnt] = fonts[i].id;
        map_files[cnt] = fonts[i].f;
        cnt++;
      }
    }
    else {
      const char * cur = aui_get_user_transition();
      for (i = 0; i < (int)(sizeof(trans) / sizeof(trans[0])); i++) {
        char tbuf[128];
        if (cur && strcmp(cur, trans[i].id) == 0) {
          snprintf(tbuf, sizeof(tbuf), "<b>%s  • Active</b>", trans[i].t);
          active_idx = cnt;
        }
        else {
          snprintf(tbuf, sizeof(tbuf), "%s", trans[i].t);
        }
        acmenu_add(menu1, tbuf, (char *) trans[i].d, "");
        map_ids[cnt++] = trans[i].id;
      }
    }

    acmenu_set_active_index(menu1, active_idx);
    acmenu_setscroll(menu1, saved_scroll);

    int nHeight = bntH + agdp() * 4;
    int nLeft = 0, nWidth = 0;
    aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
    int nY      = btnY - agdp() * 2;
    if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
      imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
    }
    imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
    ACONTROLP menubtn = imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);

    aw_show_ex(hWin, first_draw ? is_back_request : 4, 0, menubtn);
    first_draw = 0;

    byte ondispatch = 1;
    while (ondispatch) {
      dword msg = aw_dispatch(hWin);
      switch (aw_gm(msg)) {
        case 60: {
          int sel = acmenu_getselectedindex(menu1);
          saved_scroll = acmenu_getscroll(menu1);
          if (sel >= 0 && sel < cnt) {
            if (strcmp(mode, "theme") == 0)      aui_set_user_theme(map_ids[sel]);
            else if (strcmp(mode, "accent") == 0) aui_set_user_accent(map_ids[sel]);
            else if (strcmp(mode, "font") == 0)   aui_set_user_font(map_ids[sel], map_files[sel]);
            else                                  aui_set_user_transition(map_ids[sel]);
            aui_isbgredraw = 1;
          }
          ondispatch = 0; /* Stay on screen & redraw live! */
        } break;
        case 6:
          stay_on_step = 0;
          ondispatch = 0;
          break;
        case 5:
          if ((aparse_backpos > 0) && (aparse_backpos > aparse_installpos)) {
            aparse_startpos = aparse_backpos;
            aparse_backpos  = 0;
            aparse_isback   = 1;
            stay_on_step    = 0;
            ondispatch      = 0;
          }
          break;
        case 4:
          func_pos     = -4;
          stay_on_step = 0;
          ondispatch   = 0;
          break;
        case 7:
          saved_scroll = acmenu_getscroll(menu1);
          aui_isbgredraw = 1;
          ondispatch = 0;
          break;
      }
    }

    aw_destroy(hWin);
  }

  if (aparse_isback) {
    return NULL;
  }
  _FINISHBACK();
  return StringValue(strdup(""));
}

//*
//* sound(spec) - Optional non-blocking UI sound ("tap", "ok", "warn", "done", or .wav path)
//*
Value * AROMA_SOUND(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (tap|ok|warn|done|wav_path), got %d", name, argc);
  }
  _INITARGS();
  if (!a_volkey_mode()) {
    ani_audio_play(args[0]);
  }
  _FREEARGS();
  return StringValue(strdup(ani_audio_available() ? "1" : "0"));
}

//*
//* net_status() - Probe network / USB-C LAN connectivity ("online" or "offline")
//*
Value * AROMA_NET_STATUS(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) {
    return ErrorAbort(state, "%s() expects 0 or 1 arg (optional try_bringup 0|1), got %d", name, argc);
  }
  byte try_bringup = 1;
  if (argc == 1) {
    _INITARGS();
    if (strcmp(args[0], "0") == 0) try_bringup = 0;
    _FREEARGS();
  }
  if (!a_volkey_mode()) {
    ag_setbusy();
  }
  byte ok = ani_net_probe(try_bringup, NULL, 0);
  return StringValue(strdup(ok ? "online" : "offline"));
}

//*
//* require_network([title [, desc]]) - Ensures internet access (USB-C LAN in Recovery or BOOTMODE=1).
//* If offline in Recovery, warns clearly that USB-C LAN is unavailable and user MUST install in BOOTMODE=1.
//* Returns "1" if online, "0" if aborted/offline.
//*
Value * AROMA_REQUIRE_NETWORK(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 2) {
    return ErrorAbort(state, "%s() expects 0..2 args ([title [, desc]]), got %d", name, argc);
  }
  char title[128] = "Internet Connection Required";
  char extra_desc[384] = "";
  if (argc >= 1) {
    _INITARGS();
    if (args[0] && args[0][0]) snprintf(title, sizeof(title), "%s", args[0]);
    if (argc >= 2 && args[1] && args[1][0]) snprintf(extra_desc, sizeof(extra_desc), "%s", args[1]);
    _FREEARGS();
  }

  if (a_volkey_mode()) {
    if (ani_net_probe(0, NULL, 0)) {
      avk_printf("- Network online: %s", ani_net_last_iface());
      return StringValue(strdup("1"));
    }
    avk_printf("! %s", title);
    if (extra_desc[0]) avk_print_lines(extra_desc);
    avk_print_lines("! No internet connection detected in Android App Mode (BOOTMODE=1).");
    avk_print_lines("  Please enable Wi-Fi or Mobile Data and retry.");
    char * cargs[4] = { title, "Retry network check now?", "@alert", "Retry" };
    if (avk_confirm(4, cargs)) {
      if (ani_net_probe(0, NULL, 0)) {
        avk_printf("- Network online: %s", ani_net_last_iface());
        return StringValue(strdup("1"));
      }
    }
    return StringValue(strdup("0"));
  }

  aui_ensure_ready();
  byte in_android = (ag_backend() == 3) ? 1 : 0;
  ag_setbusy_withtext(in_android ? "Checking Android Network..." : "Checking Network / USB-C LAN...");
  if (ani_net_probe(in_android ? 0 : 1, NULL, 0)) {
    ani_audio_play("ok");
    return StringValue(strdup("1"));
  }

  while (1) {
    ani_audio_play("warn");
    char body[1024];
    if (in_android) {
      snprintf(body, sizeof(body),
               "%s%s"
               "<b>Status:</b> %s\n\n"
               "<#EF5350><b>No Internet Connection Detected!</b></#>\n\n"
               "Please enable <b>Wi-Fi</b> or <b>Mobile Data</b> and tap <b>Retry</b>, or tap <b>Abort</b>.",
               extra_desc[0] ? extra_desc : "",
               extra_desc[0] ? "\n\n" : "",
               ani_net_last_detail());
    }
    else {
      snprintf(body, sizeof(body),
               "%s%s"
               "<b>Status:</b> %s\n\n"
               "<#EF5350><b>No USB-C LAN / Internet in Recovery!</b></#>\n\n"
               "If your recovery kernel does not support USB-C Ethernet adapters, "
               "you <b>MUST</b> install this module in <b>Android App Mode (BOOTMODE=1)</b> "
               "via <b>Magisk, KernelSU, or APatch Manager</b> where Wi-Fi / Mobile Data is active.\n\n"
               "Plug in a USB-C LAN adapter and tap <b>Retry USB-C LAN</b>, or tap <b>Abort</b> to reboot into Android.",
               extra_desc[0] ? extra_desc : "",
               extra_desc[0] ? "\n\n" : "",
               ani_net_last_detail());
    }

    byte retry = aw_confirm(NULL, title, body, "@alert",
                            in_android ? "Retry" : "Retry USB-C LAN", "Abort");
    if (!retry) {
      return StringValue(strdup("0"));
    }
    ag_setbusy_withtext(in_android ? "Checking Android Network..." : "Probing USB-C LAN / DHCP...");
    if (ani_net_probe(in_android ? 0 : 1, NULL, 0)) {
      ani_audio_play("ok");
      return StringValue(strdup("1"));
    }
  }
}

/* Helper: copy file cleanly with 64 KB buffer + fsync */
static byte ani_handover_copy_file(const char * src, const char * dst) {
  int in_fd = open(src, O_RDONLY);
  if (in_fd < 0) return 0;
  int out_fd = open(dst, O_CREAT | O_WRONLY | O_TRUNC, 0644);
  if (out_fd < 0) {
    close(in_fd);
    return 0;
  }
  unsigned char buf[65536];
  byte ok = 1;
  while (1) {
    ssize_t r = read(in_fd, buf, sizeof(buf));
    if (r < 0) { ok = 0; break; }
    if (r == 0) break;
    ssize_t off = 0;
    while (off < r) {
      ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
      if (w <= 0) { ok = 0; break; }
      off += w;
    }
    if (!ok) break;
  }
  if (ok) fsync(out_fd);
  close(out_fd);
  close(in_fd);
  if (!ok) unlink(dst);
  return ok;
}

static void ani_handover_mkdir_p(const char * dir) {
  char tmp[256];
  snprintf(tmp, sizeof(tmp), "%s", dir);
  size_t len = strlen(tmp);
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

//*
//* handover_to_recovery([title [, desc [, auto_reboot]]])
//* Stages current wizard choices (.anipreset) + active ZIP + OpenRecoveryScript
//* from Booted Android (BOOTMODE=1) and reboots into Custom Recovery for automatic
//* unattended flashing. No-op returning "0" when already in Recovery (BOOTMODE=0).
//*
Value * AROMA_HANDOVER_TO_RECOVERY(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 3) {
    return ErrorAbort(state, "%s() expects 0..3 args ([title [, desc [, auto_reboot]]]), got %d", name, argc);
  }
  /* Already in Custom Recovery (BOOTMODE=0): no handover needed */
  if (ag_backend() != 3 && !ag_android_is_booted_env()) {
    return StringValue(strdup("0"));
  }

  char title[128] = "Reboot to Custom Recovery";
  char desc[512]  = "This operation requires Custom Recovery (TWRP / OrangeFox / AERA) to safely modify system partitions.";
  byte auto_reboot = 1;
  if (argc >= 1) {
    _INITARGS();
    if (args[0] && args[0][0]) snprintf(title, sizeof(title), "%s", args[0]);
    if (argc >= 2 && args[1] && args[1][0]) snprintf(desc, sizeof(desc), "%s", args[1]);
    if (argc >= 3 && args[2] && strcmp(args[2], "0") == 0) auto_reboot = 0;
    _FREEARGS();
  }

  char body[1024];
  snprintf(body, sizeof(body),
           "%s\n\n"
           "<b>Automatic Recovery Handover:</b>\n"
           "• All options you just selected will be saved.\n"
           "• Your phone will reboot into Custom Recovery and flash automatically via OpenRecoveryScript.\n"
           "• If your device uses a lockscreen PIN, unlock once in Recovery — flashing starts right after!\n\n"
           "<i>(Requires TWRP / OrangeFox / PitchBlack / AERA Recovery.)</i>",
           desc);

  byte confirmed = 0;
  if (a_volkey_mode()) {
    char * cargs[4] = { title, body, "@install", "Reboot & Flash" };
    confirmed = avk_confirm(4, cargs);
  }
  else {
    aui_ensure_ready();
    confirmed = aw_confirm(NULL, title, body, "@install", "Reboot & Flash", "Cancel");
  }
  if (!confirmed) {
    return StringValue(strdup("0"));
  }

  if (!a_volkey_mode()) {
    ag_setbusy_withtext("Staging Recovery Handover...");
  }

  /* 1. Pick surviving storage dir for ZIP + preset */
  const char * ani_dir = NULL;
  if (access("/sdcard", W_OK) == 0) {
    ani_handover_mkdir_p("/sdcard/ANI");
    ani_dir = "/sdcard/ANI";
  }
  else if (access("/data/media/0", W_OK) == 0) {
    ani_handover_mkdir_p("/data/media/0/ANI");
    ani_dir = "/data/media/0/ANI";
  }
  if (!ani_dir) {
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not access /sdcard/ANI to stage the flashable ZIP.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  char staged_zip[256];
  char staged_preset[256];
  snprintf(staged_zip,    sizeof(staged_zip),    "%s/.handover.zip",       ani_dir);
  snprintf(staged_preset, sizeof(staged_preset), "%s/.handover.anipreset", ani_dir);

  /* 2. Copy active ZIP to surviving storage */
  const char * src_zip = getArgv(1);
  if (!src_zip || !src_zip[0] || !ani_handover_copy_file(src_zip, staged_zip)) {
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not copy the active ZIP package to /sdcard/ANI/.handover.zip.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  /* 3. Save all current wizard choices into .handover.anipreset */
  if (ani_preset_save(staged_preset, NULL, 0) < 0) {
    unlink(staged_zip);
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not save your wizard selections to .handover.anipreset.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  /* 4. Write OpenRecoveryScript + mirror preset to /cache/recovery (or /data/cache/recovery) */
  const char * ors_dirs[] = { "/cache/recovery", "/data/cache/recovery", NULL };
  byte ors_ok = 0;
  int di;
  for (di = 0; ors_dirs[di] != NULL; di++) {
    ani_handover_mkdir_p(ors_dirs[di]);
    char ors_path[256], cp_preset[256];
    snprintf(ors_path,  sizeof(ors_path),  "%s/openrecoveryscript",   ors_dirs[di]);
    snprintf(cp_preset, sizeof(cp_preset), "%s/ani_handover.anipreset", ors_dirs[di]);
    (void) ani_handover_copy_file(staged_preset, cp_preset);

    FILE * fp = fopen(ors_path, "wb");
    if (fp) {
      fprintf(fp, "install /sdcard/ANI/.handover.zip\n");
      if (auto_reboot) {
        fprintf(fp, "reboot system\n");
      }
      fflush(fp);
      fsync(fileno(fp));
      fclose(fp);
      chmod(ors_path, 0644);
      ors_ok = 1;
      break;
    }
  }

  if (!ors_ok) {
    unlink(staged_zip);
    unlink(staged_preset);
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not write /cache/recovery/openrecoveryscript.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  sync();
  if (!a_volkey_mode()) {
    ani_audio_play("done");
  }
  a_reboot(1, "recovery");
  return StringValue(strdup("1"));
}

//*
//* filemanager
//*
Value * AROMA_FILEMANAGER(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) {
    return ErrorAbort(state, "%s() expects 0 or 1 args (optional start_path), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    avk_print_lines("- AROMA-Next Filemanager requires Custom Recovery Touch GUI.");
    return StringValue(strdup("0"));
  }
  aui_ensure_ready();
  char * start_path = NULL;
  if (argc == 1) {
    _INITARGS();
    if (args[0] != NULL && args[0][0] != '\0') {
      start_path = strdup(args[0]);
    }
    _FREEARGS();
  }
  afm_run(NULL, start_path);
  if (start_path != NULL) {
    free(start_path);
  }
  aui_isbgredraw = 1;
  return StringValue(strdup("1"));
}

/************************************[ AROMA EDIFY REGISTER ]************************************/

//*
//* Register AROMA edify functions
//*
void RegisterAroma() {
  //-- CONFIG FUNCTIONS
  RegisterFunction("setcolor",      AROMA_SETCOLOR);      //-- SET AROMA COLORSET
  RegisterFunction("ini_set",       AROMA_INI_SET);       //-- SET INI CONFIGURATION
  RegisterFunction("ini_get",       AROMA_INI_GET);       //-- GET INI CONFIGURATION
  RegisterFunction("calibrate",     AROMA_CALIBRATE);     //-- SET CALIBRATION DATA
  RegisterFunction("calibrate_matrix",     AROMA_CALIBRATE_MATRIX); //-- SET CALIBRATION MATRIX
  RegisterFunction("calibtool",     AROMA_CALIBTOOL);     //-- SHOW CALIBRATING TOOL
  //-- SET THEME
  RegisterFunction("theme",         AROMA_THEME);         //-- SET THEME
  RegisterFunction("accent",        AROMA_ACCENT);        //-- SET LIVE ACCENT COLOR
  RegisterFunction("is_volkey",     AROMA_IS_VOLKEY);     //-- CHECK BOOTMODE=1 VOLKEY MODE
  RegisterFunction("fontload",      AROMA_FONT);          //-- LOAD FONTS
  RegisterFunction("fontresload",   AROMA_FONT);          //-- LOAD FONTS
  //-- LANGUAGE FUNCTIONS
  RegisterFunction("loadlang",      AROMA_LOADLANG);       //-- Load Language File
  RegisterFunction("lang",          AROMA_LANG);           //-- Get Language Words
  //-- VARIABLE FUNCTIONS
  RegisterFunction("getvar",        AROMA_GETVAR);        //-- GET VARIABLE
  RegisterFunction("setvar",        AROMA_SAVEVAR);       //-- SET VARIABLE
  RegisterFunction("appendvar",     AROMA_SAVEVAR);       //-- APPEND STRING INTO VARIABLE
  RegisterFunction("prependvar",    AROMA_SAVEVAR);       //-- PREPEND STRING INTO VARIABLE
  //-- PROP FUNCTIONS
  RegisterFunction("file_getprop",  AROMA_FILEGETPROP);   //-- GET PROP
  RegisterFunction("prop",          AROMA_FILEGETPROP);   //-- GET PROP FROM AROMA TMP
  RegisterFunction("zipprop",       AROMA_FILEGETPROP);   //-- GET PROP FROM ZIP
  RegisterFunction("resprop",       AROMA_FILEGETPROP);   //-- GET PROP FROM AROMA RESOURCE ZIP
  RegisterFunction("sysprop",       AROMA_RECOVERYPROP);  //-- GET RECOVERY PROP
  RegisterFunction("property_get",  AROMA_RECOVERYPROP);  //-- GET RECOVERY PROP
  //-- FILE FUNCTIONS
  RegisterFunction("writetmpfile",  AROMA_WRITEFILE);     //-- WRITE STRING INTO TEMPORARY FILE
  RegisterFunction("write",         AROMA_WRITEFILE);     //-- WRITE STRING INTO FILESYSTEM
  RegisterFunction("readtmpfile",   AROMA_GETFILE);       //-- READ TEMPORARY FILE AS STRING
  RegisterFunction("read",          AROMA_GETFILE);       //-- READ FILESYSTEM AS STRING
  //-- ZIP HANDLING
  RegisterFunction("ziptotmp",      AROMA_EXTRACT);       //-- EXTRACT ZIP CONTENT INTO TMP
  RegisterFunction("restotmp",      AROMA_EXTRACT);       //-- EXTRACT RES CONTENT INTO TMP
  //-- ZIP CONTENT FUNCTIONS
  RegisterFunction("readfile",      AROMA_ZIPREAD);       //-- [Deprecated] - Renamed to zipread
  RegisterFunction("readfile_aroma", AROMA_RESREAD);      //-- [Deprecated] - Renamed to resread
  RegisterFunction("zipread",       AROMA_ZIPREAD);       //-- Read String From Zip
  RegisterFunction("resread",       AROMA_RESREAD);       //-- Read Strinf From Resource
  //-- EXEC
  RegisterFunction("zipexec",       AROMA_EXEC);          //-- Exec Program From Zip
  RegisterFunction("resexec",       AROMA_EXEC);          //-- Exec Program From Resource
  RegisterFunction("run_program",   AROMA_EXEC);          //-- Run Program/Exec
  RegisterFunction("exec",          AROMA_EXEC);          //-- Run Prohram/Exec
  //-- MAIN UI FUNCTIONS (With Next & Back Buttons)
  RegisterFunction("anisplash",     AROMA_ANISPLASH);     //-- SPLASH SCREEN
  RegisterFunction("splash",        AROMA_SPLASH);        //-- SPLASH SCREEN
  RegisterFunction("checkbox",      AROMA_CHECKBOX);      //-- CHECKBOX
  RegisterFunction("form",          AROMA_CHECKOPT);      //-- CHECKBOX
  RegisterFunction("selectbox",     AROMA_SELECTBOX);     //-- SELECTBOX
  RegisterFunction("textbox",       AROMA_TEXTBOX);       //-- TEXTBOX
  RegisterFunction("viewbox",       AROMA_VIEWBOX);       //-- VIEWBOX
  RegisterFunction("checkviewbox",  AROMA_VIEWBOX);       //-- VIEWBOX
  RegisterFunction("agreebox",      AROMA_TEXTBOX);       //-- AGREEBOX
  RegisterFunction("menubox",       AROMA_MENUBOX);       //-- MENUBOX
  RegisterFunction("slider",        AROMA_SLIDER);        //-- INTERACTIVE SLIDER CONTROL
  RegisterFunction("inputbox",      AROMA_INPUTBOX);      //-- NATIVE TOUCH KEYBOARD INPUT PROMPT
  RegisterFunction("summary",       AROMA_SUMMARY);       //-- MATERIAL 3 PRE-FLASH REVIEW CARD
  RegisterFunction("preset_save",   AROMA_PRESET_SAVE);   //-- EXPORT .anipreset FILE
  RegisterFunction("preset_load",   AROMA_PRESET_LOAD);   //-- RELOAD .anipreset FILE
  RegisterFunction("sound",         AROMA_SOUND);         //-- OPTIONAL NON-BLOCKING UI SOUND
  RegisterFunction("net_status",    AROMA_NET_STATUS);    //-- PROBE NETWORK / USB-C LAN STATUS
  RegisterFunction("require_network", AROMA_REQUIRE_NETWORK); //-- REQUIRE ONLINE (USB-C LAN OR BOOTMODE=1)
  RegisterFunction("handover_to_recovery", AROMA_HANDOVER_TO_RECOVERY); //-- STAGE PRESET + ORS & REBOOT TO RECOVERY
  RegisterFunction("live_appearance", AROMA_LIVE_APPEARANCE); //-- STAY-OPEN LIVE THEME/ACCENT/FONT/TRANSITION PICKER
  //-- INSTALL UI
  RegisterFunction("install",       AROMA_INSTALL);       //-- START INSTALLATION PROCCESS
  RegisterFunction("filemanager",   AROMA_FILEMANAGER);   //-- INTEGRATED FILE & MODULE MANAGER
  //-- DIALOG UI FUNCTIONS
  RegisterFunction("alert",         AROMA_ALERT);         //-- ALERT DIALOG
  RegisterFunction("textdialog",    AROMA_TEXTDIALOG);    //-- TEXT DIALOG
  RegisterFunction("confirm",       AROMA_CONFIRM);       //-- CONFIRM DIALOG
  //-- DISK INFO FUNCTIONS
  RegisterFunction("getdisksize",         AROMA_GETPART); //-- GET DISK SIZE
  RegisterFunction("getdiskfree",         AROMA_GETPART); //-- GET DISK FREE
  RegisterFunction("getdiskusedpercent",  AROMA_GETPART); //-- GET DISKUSAGE AS PERCENTAGE
  //-- COMPARISON & MATH
  RegisterFunction("cmp", AROMA_CMP);                     //-- COMPARE INTEGER
  RegisterFunction("cal", AROMA_CAL);                     //-- CALCULATE INTEGER
  RegisterFunction("iif", AROMA_IIF);                     //-- INLINE IF
  //-- ETC
  RegisterFunction("exit",          AROMA_EXIT);          //-- TERMINATE PROCCESS
  RegisterFunction("pleasewait",    AROMA_PLEASEWAIT);    //-- SHOW WAIT SCREEN
  RegisterFunction("reboot",        AROMA_REBOOT);        //-- REBOOT DEVICE
  //-- SEQUENCES
  RegisterFunction("back",          AROMA_BACK);          //-- BACK TO PREVIOUS WIZARD
  RegisterFunction("goto",          AROMA_GOTO);          //-- Go To Section
  RegisterFunction("gotolabel",     AROMA_GOLABEL);        //-- Get Current Position
  //-- INCLUDE
  RegisterFunction("include",        AROMA_INCLUDE);        //-- INCLUDE SCRIPT
  RegisterFunction("eval",            AROMA_EVAL);        //-- EVAL SCRIPT
}

/************************************[ START AND PARSE SCRIPT ]************************************/

//*
//* AROMA PARSING & PROCCESSING SCRIPT
//*
byte aui_start() {
  //-- LOAD CONFIG SCRIPT
  AZMEM script_installer;
  
  if (!az_readmem(&script_installer, AROMA_CFG, 0)) {
    return 0;
  }
  
  char * script_data = script_installer.data;
  
  if (script_installer.sz > 3) {
    //-- Check UTF-8 File Header
    if ((script_data[0] == 0xEF) &&
        (script_data[1] == 0xBB) &&
        (script_data[2] == 0xBF)) {
      script_data += 3;
      LOGS("aroma-config was UTF-8\n");
    }
  }
  
  //-- CLEANUP THEME:
  int i = 0;
  
  for (i = 0; i < AROMA_THEME_CNT; i++) {
    acfg()->theme[i] = NULL;
    acfg()->theme_9p[i] = 0;
  }
  
  //-- EDIFY REGISTRATION:
  RegisterBuiltins();
  RegisterAroma();
  FinishRegistration();
  //-- PARSE CONFIG SCRIPT
  aui_strip_cr(script_data);
  Expr * root;
  int error_count = 0;
  yy_scan_string(script_data);
  int error = yyparse(&root, &error_count);
  
  if (error != 0 || error_count > 0) {
    vibrate(50);
    fprintf(apipe(), "ui_print\n");
    fprintf(apipe(), "ui_print SYNTAX ERROR!!! aroma-config on line %d col %d\n", yyErrLine(), yyErrCol());
    fprintf(apipe(), "ui_print\n");
    usleep(200000);
    vibrate(50);
    return 0;
  }
  
  //-- EVALUATE CONFIG SCRIPT
  State state;
  state.cookie = NULL;
  state.script = script_data;
  state.errmsg = NULL;
  char * result = NULL;
  //-- EVALUATE & TEST FOR BACK ACTIONS
  if (!a_volkey_mode()) {
    ag_canvas(&aui_bg, agw(), agh());
    ag_canvas(&aui_win_bg, agw(), agh());
  }
  aparse_installpos = 0;
  //-- Init Config, Fonts & Persistent User Preferences (.aroma-next.conf)
  acfg_init();
  ani_settings_load();
  
  do {
    alang_release();
    aui_isbgredraw = 1;
    
    if (result != NULL) {
      free(result);
    }
    
    if (aparse_isback) {
      aparse_is_back_request = 1;
    }
    
    aparse_history_pos  = 0;
    aparse_isback       = 0;
    aparse_current_position = 0;
    if (aroma_has_user_theme) {
      snprintf(aroma_theme_request, 64, "%s", aroma_user_theme);
    }
    else {
      snprintf(aroma_theme_request, 64, "");
    }
    aroma_theme_new_request = 1;
    result = Evaluate(&state, root);
  }
  while (aparse_isback);
  
  if (!a_volkey_mode()) {
    aui_release_cached_icons();
    ag_ccanvas(&aui_win_bg);
    ag_ccanvas(&aui_bg);
  }
  
  //-- CLEANUP & ERROR HANDLER
  if (result == NULL) {
    byte res = 0;
    
    if (state.errmsg == NULL) {
      if (!a_volkey_install_stopped()) {
        if (a_volkey_mode()) {
          avk_print_lines("AROMA Installer Terminated...");
        }
        else {
          fprintf(apipe(), "ui_print AROMA Installer Terminated...\nui_print\n");
        }
      }
      res = 1;
    }
    else {
      if (a_volkey_mode()) {
        avk_printf("ERROR!!! aroma-config: %s", state.errmsg);
      }
      else {
        vibrate(50);
        fprintf(apipe(), "ui_print ERROR!!! aroma-config: %s\nui_print\n", state.errmsg);
        usleep(200000);
        vibrate(50);
      }
    }
    
    free(script_installer.data);
    free(state.errmsg);
    alang_release();
    atheme_releaseall();
    return res;
  }
  else {
    free(script_installer.data);
    free(result);
  }
  
  alang_release();
  atheme_releaseall();
  return 1;
}
