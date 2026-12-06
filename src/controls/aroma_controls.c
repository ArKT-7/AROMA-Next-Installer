/*
 * Copyright (C) 2011-2012 Ahmad Amarullah ( http://amarullz.com/ )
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
 * AROMA UI: Main AROMA UI Window
 *
 */
#include <sched.h>
#include <time.h>
#include "aroma_controls_internal.h"

static long long aw_now_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ((long long) ts.tv_sec * 1000000LL) + ((long long) ts.tv_nsec / 1000LL);
}

static inline float aw_ease_out_cubic(float t) {
  if (t <= 0.0f) return 0.0f;
  if (t >= 1.0f) return 1.0f;
  float u = 1.0f - t;
  return 1.0f - (u * u * u);
}

static inline void aw_anim_pace(long long frame_start_us) {
  /* DRM Atomic KMS commits sync natively to panel VSYNC (60/90/120Hz+).
   * On fbdev (which may not VSYNC-block), cap pacing at ~120Hz. */
  if (ag_backend() != 2) {
    long long dt = aw_now_us() - frame_start_us;
    if (dt < 8000LL) {
      usleep((useconds_t)(8000LL - dt));
    }
  }
}

/***************************[ GLOBAL VARIABLES ]**************************/
AC_CONFIG acfg_var;
byte      on_dialog_window = 0;

/***************************[ CONFIG FUNCTIONS ]**************************/
AC_CONFIG * acfg() {
  return &acfg_var;
}
void acfg_reset_text() {
  snprintf(acfg_var.text_ok, 64, "OK");
  snprintf(acfg_var.text_next, 64, "Next");
  snprintf(acfg_var.text_back, 64, "Back");
  snprintf(acfg_var.text_yes, 64, "Yes");
  snprintf(acfg_var.text_no, 64, "No");
  snprintf(acfg_var.text_about, 64, "About");
  snprintf(acfg_var.text_calibrating, 64, "Calibrating Tools");
  snprintf(acfg_var.text_quit, 64, "Quit Installation");
  snprintf(acfg_var.text_quit_msg, 128, "Are you sure to quit the installer?");
  snprintf(acfg_var.icon_next, 128, "@next");
  snprintf(acfg_var.icon_back, 128, "@back");
}
void acfg_init_ex(byte themeonly) {
  acfg_var.winbg        = ag_rgb(0xf0, 0xf0, 0xf0);
  acfg_var.winbg_g      = ag_rgb(0xee, 0xee, 0xee);
  acfg_var.dialogbg     = acfg_var.winbg;
  acfg_var.dialogbg_g   = acfg_var.winbg_g;
  acfg_var.textbg       = ag_rgb(0xff, 0xff, 0xff);
  acfg_var.textfg       = ag_rgb(0x00, 0x00, 0x00);
  acfg_var.textfg_gray  = ag_rgb(0x88, 0x88, 0x88);
  acfg_var.winfg_gray   = acfg_var.textfg_gray;
  acfg_var.winfg        = acfg_var.textfg;
  acfg_var.dialogfg     = acfg_var.textfg;
  acfg_var.controlbg    = ag_rgb(0xf5, 0xf5, 0xf5);
  acfg_var.controlbg_g  = ag_rgb(0xdf, 0xdf, 0xdf);
  acfg_var.controlfg    = ag_rgb(0x44, 0x44, 0x44);
  acfg_var.selectbg     = ag_rgb(158, 228, 32);
  acfg_var.selectbg_g   = ag_rgb(106, 160, 44);
  acfg_var.selectfg     = ag_rgb(0xff, 0xff, 0xff);
  acfg_var.titlebg      = ag_rgb(0x22, 0x22, 0x22);
  acfg_var.titlebg_g    = ag_rgb(0x11, 0x11, 0x11);
  acfg_var.titlefg      = ag_rgb(0xff, 0xff, 0xff);
  acfg_var.dlgtitlebg   = acfg_var.titlebg;
  acfg_var.dlgtitlebg_g = acfg_var.titlebg_g;
  acfg_var.dlgtitlefg   = acfg_var.titlefg;
  acfg_var.navbg        = ag_rgb(0xf5, 0xf5, 0xf5);
  acfg_var.navbg_g      = ag_rgb(0xdf, 0xdf, 0xdf);
  acfg_var.scrollbar    = ag_rgb(0x66, 0x66, 0x66);
  acfg_var.border       = ag_rgb(0xcc, 0xcc, 0xcc);
  acfg_var.border_g     = ag_rgb(0x99, 0x99, 0x99);
  acfg_var.progressglow = acfg_var.selectbg;
  acfg_var.winroundsz   = 3;
  acfg_var.roundsz      = 2;
  acfg_var.btnroundsz   = 2;
  acfg_var.fadeframes   = 5;
  acfg_var.vibrate      = 5;
  set_vibrate_rate(acfg()->vibrate);
  snprintf(acfg_var.themename, 64, "");
  
  if (themeonly == 0) {
    acfg_reset_text();
    snprintf(acfg_var.rom_name, 128, AROMA_NAME);
    snprintf(acfg_var.rom_version, 128, AROMA_VERSION);
    snprintf(acfg_var.rom_author, 128, AROMA_BUILD_A);
    snprintf(acfg_var.rom_device, 128, "Not Defined");
    snprintf(acfg_var.rom_date, 128, AROMA_BUILD);
    acfg_var.ckey_up      = 0;
    acfg_var.ckey_down    = 0;
    acfg_var.ckey_select  = 0;
    acfg_var.ckey_back    = 0;
    acfg_var.ckey_menu    = 0;
  }
  
  atheme_releaseall();
}
void acfg_init() {
  acfg_init_ex(0);
}

/***************************[ THEME ]**************************/
static char theme_name[AROMA_THEME_CNT][27] = {
  "img.background",
  "img.titlebar",
  "img.navbar",
  "img.dialog",
  "img.dialog.titlebar",
  "img.progress",
  "img.prograss.fill",
  "img.selection",
  "img.selection.push",
  "img.button",
  "img.button.focus",
  "img.button.push",
  "img.checkbox",
  "img.checkbox.focus",
  "img.checkbox.push",
  "img.checkbox.on",
  "img.checkbox.on.focus",
  "img.checkbox.on.push",
  "img.radio",
  "img.radio.focus",
  "img.radio.push",
  "img.radio.on",
  "img.radio.on.focus",
  "img.radio.on.push"
};
void atheme_releaseall() {
  int i = 0;
  
  for (i = 0; i < AROMA_THEME_CNT; i++) {
    if (acfg_var.theme[i] != NULL) {
      apng_close(acfg_var.theme[i]);
      free(acfg_var.theme[i]);
    }
    
    acfg_var.theme[i]   = NULL;
    acfg_var.theme_9p[i] = 0;
  }
}
void atheme_release(char * key) {
  int i = 0;
  
  for (i = 0; i < AROMA_THEME_CNT; i++) {
    if (strcmp(theme_name[i], key) == 0) {
      if (acfg_var.theme[i] != NULL) {
        apng_close(acfg_var.theme[i]);
        free(acfg_var.theme[i]);
        acfg_var.theme[i] = NULL;
        acfg_var.theme_9p[i] = 0;
      }
      
      return;
    }
  }
  
  return;
}
PNGCANVASP atheme_create(char * key, char * path) {
  int id = atheme_id(key);
  
  if (id != -1) {
    PNGCANVAS * ap = malloc(sizeof(PNGCANVAS));
    
    if (apng_load(ap, path)) {
      if (acfg_var.theme[id] != NULL) {
        apng_close(acfg_var.theme[id]);
        free(acfg_var.theme[id]);
        acfg_var.theme[id] = NULL;
        acfg_var.theme_9p[id] = 0;
      }
      
      acfg_var.theme[id]  = ap;
      int ln = strlen(path) - 1;
      acfg_var.theme_9p[id] = 0;
      
      if (ln > 2) {
        if ((path[ln] == '9') && (path[ln - 1] == '.')) {
          acfg_var.theme_9p[id] = 1;
        }
      }
      
      return ap;
    }
    
    free(ap);
  }
  
  return NULL;
}
byte atheme_draw(char * key, CANVAS * _b, int x, int y, int w, int h) {
  return atheme_id_draw(atheme_id(key), _b, x, y, w, h);
}
byte atheme_id_draw(int id, CANVAS * _b, int x, int y, int w, int h) {
  if (id < 0) {
    return 0;
  }
  
  if (id >= AROMA_THEME_CNT) {
    return 0;
  }
  
  if (acfg_var.theme[id] != NULL) {
    if (acfg_var.theme_9p[id]) {
      return apng9_draw(_b, acfg_var.theme[id], x, y, w, h, NULL, 1);
    }
    else {
      return apng_stretch(
               _b,
               acfg_var.theme[id],
               x, y, w, h,
               0, 0, acfg_var.theme[id]->w, acfg_var.theme[id]->h);
    }
  }
  
  return 0;
}
PNGCANVASP atheme(char * key) {
  int i = 0;
  
  for (i = 0; i < AROMA_THEME_CNT; i++) {
    if (strcmp(theme_name[i], key) == 0) {
      return acfg_var.theme[i];
    }
  }
  
  return NULL;
}
int atheme_id(char * key) {
  int i = 0;
  
  for (i = 0; i < AROMA_THEME_CNT; i++) {
    if (strcmp(theme_name[i], key) == 0) {
      return i;
    }
  }
  
  return -1;
}
char * atheme_key(int id) {
  if (id < 0) {
    return NULL;
  }
  
  if (id >= AROMA_THEME_CNT) {
    return NULL;
  }
  
  return theme_name[id];
}


/***************************[ WINDOW FUNCTIONS ]**************************/
//-- CREATE WINDOW
AWINDOWP aw(CANVAS * bg) {
  ag_setbusy();
  //sleep(4);
  //-- Create Window
  AWINDOWP win = (AWINDOWP) malloc(sizeof(AWINDOW));
  
  if (win == NULL) {
    return NULL;
  }
  
  //-- Create Canvas & Draw BG
  ag_canvas(&win->c, agw(), agh());
  ag_draw(&win->c, bg, 0, 0);
  //-- Initializing Variables
  win->bg           = bg;
  win->controls     = NULL;
  win->controln     = 0;
  win->threadnum    = 0;
  win->focusIndex   = -1;
  win->touchIndex   = -1;
  win->isActived    = 0;
  //-- RETURN
  return win;
}
void aw_set_on_dialog(byte d) {
  on_dialog_window = d;
}
//-- DESTROY WINDOW
void aw_destroy(AWINDOWP win) {
  ag_setbusy();
  //-- Set To Unactive (atomic release so control threads exit promptly)
  __atomic_store_n(&win->isActived, 0, __ATOMIC_RELEASE);
  //-- Wait Thread To Closed
  int threadwait_n = 0;
  
  while (__atomic_load_n(&win->threadnum, __ATOMIC_ACQUIRE) > 0) {
    usleep(500);
    
    if (threadwait_n++ > 2000) {
      break;
    }
  }
  
  //-- Cleanup Controls
  if (win->controln > 0) {
    int i;
    ACONTROLP * controls = (ACONTROLP *) win->controls;
    
    for (i = win->controln - 1; i >= 0; i--) {
      controls[i]->ondestroy((void *) controls[i]);
      free(controls[i]);
    }
    
    free(win->controls);
  }
  
  //-- Cleanup Window
  ag_ccanvas(&win->c);
  free(win);
}

//-- Add Control Into Window
void aw_add(AWINDOWP win, ACONTROLP ctl) {
  if (win->controln > 0) {
    int i;
    void ** tmpctls   = win->controls;
    win->controls     = malloc( sizeof(ACONTROLP) * (win->controln + 1) );
    
    for (i = 0; i < win->controln; i++) {
      win->controls[i] = tmpctls[i];
    }
    
    win->controls[win->controln] = (void *) ctl;
    free(tmpctls);
  }
  else {
    win->controls    = malloc(sizeof(ACONTROLP));
    win->controls[0] = (void *) ctl;
  }
  
  win->controln++;
}

//-- Draw Window
void aw_draw(AWINDOWP win) {
  if (!win->isActived) {
    return;
  }
  
  ag_draw(NULL, &win->c, 0, 0);
  ag_sync();
}

//-- Redraw Window & Controls
void aw_redraw_ex(AWINDOWP win, byte syncnow) {
  if (!win->isActived) {
    return;
  }
  
  if (win->controln > 0) {
    int i;
    
    for (i = 0; i < win->controln; i++) {
      ACONTROLP ctl = (ACONTROLP) win->controls[i];
      
      if (ctl->ondraw != NULL) {
        ctl->ondraw(ctl);
      }
    }
  }
  
  if (syncnow) {
    ag_draw(NULL, &win->c, 0, 0);
  }
}

void aw_redraw(AWINDOWP win) {
  aw_redraw_ex(win, 1);
}

//-- Show Window
void aw_show_ex2(AWINDOWP win, byte anitype, int x, int pos, int w, int h, ACONTROLP firstFocus) {
  __atomic_store_n(&win->threadnum, 0, __ATOMIC_RELEASE);
  __atomic_store_n(&win->isActived, 1, __ATOMIC_RELEASE);
  
  //-- Find First Focus
  if (win->controln > 0) {
    int i;
    
    if (firstFocus != NULL) {
      for (i = 0; i < win->controln; i++) {
        ACONTROLP ctl = (ACONTROLP) win->controls[i];
        
        if (firstFocus == ctl) {
          if (ctl->onfocus != NULL) {
            if (ctl->onfocus(ctl)) {
              win->focusIndex = i;
              break;
            }
          }
        }
      }
    }
    
    if (win->focusIndex == -1) {
      for (i = 0; i < win->controln; i++) {
        ACONTROLP ctl = (ACONTROLP) win->controls[i];
        
        if (ctl->onfocus != NULL) {
          if (ctl->onfocus(ctl)) {
            win->focusIndex = i;
            break;
          }
        }
      }
    }
  }
  
  if (acfg()->fadeframes > 0 && strcmp(aui_get_user_transition(), "none") != 0) {
    if (anitype == 0) {
      //-- Smooth 60-120Hz VSYNC Crossfade
      aw_redraw_ex(win, 0);
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, agw(), agh());
      ag_draw(&cbg, agc(), 0, 0);
      long long t0 = aw_now_us();
      const long long dur_us = 170000LL;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        byte alpha = (byte)(20.0f + (235.0f * ease));
        ag_draw(&tmpb, &cbg, 0, 0);
        ag_draw_strecth_ex(
          &tmpb,
          &win->c,
          0, 0, agw(), agh(),
          0, 0, agw(), agh(), alpha, 1
        );
        ag_draw(NULL, &tmpb, 0, 0);
        ag_sync();
        aw_anim_pace(f0);
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 1) {
      //-- Bottom Top (Smooth time-based VSYNC slide, clipped to sheet X/W so landscape side gutters stay crisp)
      aw_redraw_ex(win, 0);
      if (pos < 0) pos = 0;
      int sx = (x > 0 && x < agw()) ? x : 0;
      int sw = (w > 0 && sx + w <= agw()) ? w : (agw() - sx);
      int drawh = agh() - pos;
      long long t0 = aw_now_us();
      const long long dur_us = 180000LL;
      int last_off = -1;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        int off = (int)(ease * (float) drawh);
        if (off < 1) off = 1;
        if (off >= drawh) break;
        if (off != last_off) {
          ag_draw_ex(NULL, &win->c, sx, agh() - off, sx, pos, sw, drawh);
          ag_sync();
          last_off = off;
        }
        aw_anim_pace(f0);
      }
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 2) {
      //-- Right Left (Smooth time-based VSYNC slide)
      aw_redraw_ex(win, 0);
      int drawh = agh() - pos;
      int sw = agw();
      CANVAS cbg;
      ag_canvas(&cbg, agw(), agh());
      ag_draw(&cbg, agc(), 0, 0);
      long long t0 = aw_now_us();
      const long long dur_us = 200000LL;
      int last_off = -1;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        int off = (int)(ease * (float) sw);
        if (off < 1) off = 1;
        if (off >= sw) break;
        if (off != last_off) {
          ag_draw_ex(NULL, &cbg, -off, pos, 0, pos, sw, drawh);
          ag_draw_ex(NULL, &win->c, sw - off, pos, 0, pos, sw, drawh);
          ag_sync();
          last_off = off;
        }
        aw_anim_pace(f0);
      }
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 3) {
      //-- Left Right (Smooth time-based VSYNC slide)
      aw_redraw_ex(win, 0);
      int drawh = agh() - pos;
      int sw = agw();
      CANVAS cbg;
      ag_canvas(&cbg, agw(), agh());
      ag_draw(&cbg, agc(), 0, 0);
      long long t0 = aw_now_us();
      const long long dur_us = 200000LL;
      int last_off = -1;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        int off = (int)(ease * (float) sw);
        if (off < 1) off = 1;
        if (off >= sw) break;
        if (off != last_off) {
          ag_draw_ex(NULL, &cbg, off, pos, 0, pos, sw, drawh);
          ag_draw_ex(NULL, &win->c, -(sw - off), pos, 0, pos, sw, drawh);
          ag_sync();
          last_off = off;
        }
        aw_anim_pace(f0);
      }
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 5) {
      //-- Dialog Scale + Fade (Single reused canvas, zero pre-render freeze)
      ag_sync();
      aw_redraw_ex(win, 0);
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, w, h);
      ag_draw(&cbg, agc(), 0, 0);
      int xc = w / 2;
      int yc = h / 2;
      long long t0 = aw_now_us();
      const long long dur_us = 160000LL;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        float sc = 0.86f + (0.14f * ease);
        int wtarget = (int)((float) w * sc);
        int htarget = (int)((float) h * sc);
        if (wtarget < 2) wtarget = 2;
        if (htarget < 2) htarget = 2;
        byte alpha = (byte)(40.0f + (215.0f * ease));
        ag_draw_ex(&tmpb, &cbg, 0, 0, x, pos, w, h);
        ag_draw_strecth_ex(
          &tmpb,
          &win->c,
          xc - wtarget / 2, yc - htarget / 2, wtarget, htarget,
          x, pos, w, h, alpha, 1
        );
        ag_draw(NULL, &tmpb, x, pos);
        ag_sync();
        aw_anim_pace(f0);
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 6) {
      //-- Stack Right to Left (Single reused canvas, time-based)
      ag_sync();
      aw_redraw_ex(win, 0);
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, w, h);
      ag_draw(&cbg, agc(), 0, 0);
      int yc = h / 2;
      long long t0 = aw_now_us();
      const long long dur_us = 190000LL;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        float sc = 0.85f + (0.15f * ease);
        int wtarget = (int)((float) w * sc);
        int htarget = (int)((float) h * sc);
        int xtarget = (int)((float) w * ease);
        if (wtarget < 2) wtarget = 2;
        if (htarget < 2) htarget = 2;
        byte alpha = (byte)(ease * 255.0f);
        ag_draw_strecth_ex(
          &tmpb,
          &win->c,
          w - wtarget, yc - htarget / 2, wtarget, htarget,
          x, pos, w, h, alpha, 0
        );
        if (w - xtarget > 0) {
          ag_draw_ex(&tmpb, &cbg, 0, 0, x + xtarget, pos, w - xtarget, h);
        }
        ag_draw(NULL, &tmpb, x, pos);
        ag_sync();
        aw_anim_pace(f0);
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 7) {
      //-- Stack Left to Right (Single reused canvas, time-based)
      ag_sync();
      aw_redraw_ex(win, 0);
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, w, h);
      ag_draw(&cbg, agc(), 0, 0);
      int yc = h / 2;
      long long t0 = aw_now_us();
      const long long dur_us = 190000LL;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = 1.0f - aw_ease_out_cubic((float) elapsed / (float) dur_us);
        float sc = 0.85f + (0.15f * ease);
        int wtarget = (int)((float) w * sc);
        int htarget = (int)((float) h * sc);
        int xtarget = (int)((float) w * ease);
        if (wtarget < 2) wtarget = 2;
        if (htarget < 2) htarget = 2;
        byte alpha = (byte)(ease * 255.0f);
        ag_draw_strecth_ex(
          &tmpb,
          &cbg,
          w - wtarget, yc - htarget / 2, wtarget, htarget,
          x, pos, w, h, alpha, 0
        );
        if (w - xtarget > 0) {
          ag_draw_ex(&tmpb, &win->c, 0, 0, x + xtarget, pos, w - xtarget, h);
        }
        ag_draw(NULL, &tmpb, x, pos);
        ag_sync();
        aw_anim_pace(f0);
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else if (anitype == 8 || anitype == 9) {
      //-- Material Zoom + Fade (8 = Zoom In Forward, 9 = Zoom Out Back)
      ag_sync();
      aw_redraw_ex(win, 0);
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, w, h);
      ag_draw(&cbg, agc(), 0, 0);
      int xc = w / 2;
      int yc = h / 2;
      long long t0 = aw_now_us();
      const long long dur_us = 180000LL;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float ease = aw_ease_out_cubic((float) elapsed / (float) dur_us);
        float sc = (anitype == 8) ? (0.90f + (0.10f * ease)) : (1.08f - (0.08f * ease));
        int wtarget = (int)((float) w * sc);
        int htarget = (int)((float) h * sc);
        if (wtarget < 2) wtarget = 2;
        if (htarget < 2) htarget = 2;
        byte alpha = (byte)(30.0f + (225.0f * ease));
        ag_draw_ex(&tmpb, &cbg, 0, 0, x, pos, w, h);
        ag_draw_strecth_ex(
          &tmpb,
          &win->c,
          xc - wtarget / 2, yc - htarget / 2, wtarget, htarget,
          x, pos, w, h, alpha, 1
        );
        ag_draw(NULL, &tmpb, x, pos);
        ag_sync();
        aw_anim_pace(f0);
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
    else {
      //-- No Effect
      aw_redraw(win);
      ag_sync();
    }
  }
  else {
    //-- No Effect
    aw_redraw(win);
    ag_sync();
  }
  
  ui_clear_key_queue_ex();
}
void aw_show_ex(AWINDOWP win, byte anitype, int pos, ACONTROLP firstFocus) {
  aw_show_ex2(win, anitype, 0, pos, agw(), agh(), firstFocus);
}
//-- Show Window
void aw_show(AWINDOWP win) {
  aw_show_ex(win, 0, 0, NULL);
}

//-- Show Window
/*
void aw_show(AWINDOWP win) {
  win->threadnum    = 0;
  win->isActived    = 1;

  //-- Find First Focus
  if (win->controln > 0) {
    int i;

    for (i = 0; i < win->controln; i++) {
      ACONTROLP ctl = (ACONTROLP) win->controls[i];

      if (ctl->onfocus != NULL) {
        if (ctl->onfocus(ctl)) {
          win->focusIndex = i;
          break;
        }
      }
    }
  }

  aw_redraw(win);
  ag_sync_fade(acfg_var.fadeframes);
}
*/

//-- Post Message
void aw_post(dword msg) {
  atouch_send_message(msg);
}

//-- Check Mouse Event
byte aw_touchoncontrol(ACONTROLP ctl, int x, int y) {
  int wx  = ctl->x;
  int wx2 = wx + ctl->w;
  int wy  = ctl->y;
  int wy2 = wy + ctl->h;
  
  if ((x >= wx) && (x < wx2) && (y >= wy) && (y < wy2)) {
    return 1;
  }
  
  return 0;
}

//-- Set Focus
byte aw_setfocus(AWINDOWP win, ACONTROLP ctl) {
  if (!win->isActived) {
    return 0;
  }
  
  int i;
  
  for (i = 0; i < win->controln; i++) {
    ACONTROLP fctl = (ACONTROLP) win->controls[i];
    
    if (fctl == ctl) {
      if (fctl->onfocus != NULL) {
        if (fctl->onfocus(fctl)) {
          int pf = win->focusIndex;
          win->focusIndex = i;
          
          if ((pf != -1) && (pf != i)) {
            ACONTROLP pctl = (ACONTROLP) win->controls[pf];
            pctl->onblur(pctl);
          }
          
          aw_draw(win);
          return 1;
        }
      }
    }
  }
  
  return 0;
}

//-- Forward declaration for keeping Appearance Hub open across live screen rotation
byte aw_reopen_appearance = 0;

//-- Dispatch Messages
dword aw_dispatch(AWINDOWP win) {
  dword msg;
  int i;
  // ui_clear_key_queue();

  if (!on_dialog_window && aw_reopen_appearance) {
    aw_reopen_appearance = 0;
    byte resmenu = aw_themes_submenu(win);
    if (resmenu == 3) {
      return aw_msg(7, 0, 0, 0);
    }
  }
  
  while (1) {
    //-- Wait For Event
    ATEV        atev;
    int action  = atouch_wait(&atev);
    //-- Reset Message Value
    msg         = aw_msg(0, 0, 0, 0);
    
    //-- Check an Action Value
    switch (action) {
      case ATEV_MESSAGE: {
          msg = atev.msg;
        }
        break;
        
      case ATEV_MENU: {
          if (!atev.d) {
            if (!on_dialog_window) {
              byte resmenu = aw_showmenu(win);
              
              if (resmenu == 2) {
                msg = aw_msg(4, 0, 0, 0);
              }
              else if (resmenu == 3) {
                msg = aw_msg(7, 0, 0, 0);
              }
            }
            else if (on_dialog_window == 2) {
              msg = aw_msg(5, 0, 0, 0);
            }
          }
        }
        break;
        
      case ATEV_BACK: {
          if (!atev.d) {
            msg = aw_msg(5, 0, 0, 0);
          }
        }
        break;
        
      case ATEV_DOWN:
      case ATEV_RIGHT:
        if (!atev.d) {
          if (win->focusIndex != -1) {
            ACONTROLP ctl = (ACONTROLP) win->controls[win->focusIndex];
            
            if (ctl->oninput != NULL) {
              msg = ctl->oninput((void *)ctl, action, &atev);
            }
            
            if (aw_gl(msg) == 0) {
              for (i = win->focusIndex + 1; i < win->controln; i++) {
                ACONTROLP fctl = (ACONTROLP) win->controls[i];
                
                if (fctl->onfocus != NULL) {
                  if (fctl->onfocus(fctl)) {
                    win->focusIndex = i;
                    ctl->onblur(ctl);
                    aw_draw(win);
                    break;
                  }
                }
              }
            }
          }
        }
        
        break;
        
      case ATEV_UP:
      case ATEV_LEFT:
        if (!atev.d) {
          if (win->focusIndex != -1) {
            ACONTROLP ctl = (ACONTROLP) win->controls[win->focusIndex];
            
            if (ctl->oninput != NULL) {
              msg = ctl->oninput((void *)ctl, action, &atev);
            }
            
            if (aw_gl(msg) == 0) {
              for (i = win->focusIndex - 1; i >= 0; i--) {
                ACONTROLP fctl = (ACONTROLP) win->controls[i];
                
                if (fctl->onfocus != NULL) {
                  if (fctl->onfocus(fctl)) {
                    win->focusIndex = i;
                    ctl->onblur(ctl);
                    aw_draw(win);
                    break;
                  }
                }
              }
            }
          }
        }
        
        break;
        
      case ATEV_SELECT: {
          if (win->focusIndex != -1) {
            ACONTROLP ctl = (ACONTROLP) win->controls[win->focusIndex];
            
            if (ctl->oninput != NULL) {
              msg = ctl->oninput((void *)ctl, action, &atev);
            }
          }
        }
        break;
        
      case ATEV_MOUSEDN: {
          if (win->controln > 0) {
            int i;
            
            for (i = win->controln - 1; i >= 0; i--) {
              ACONTROLP ctl = (ACONTROLP) win->controls[i];
              
              if (aw_touchoncontrol(ctl, atev.x, atev.y)) {
                if (ctl->oninput != NULL) {
                  msg             = ctl->oninput((void *)ctl, action, &atev);
                  win->touchIndex = i;
                  break;
                }
              }
            }
          }
        }
        break;
        
      case ATEV_MOUSEUP: {
          if (win->touchIndex != -1) {
            ACONTROLP ctl = (ACONTROLP) win->controls[win->touchIndex];
            
            if (ctl->oninput != NULL) {
              msg             = ctl->oninput((void *)ctl, action, &atev);
            }
            
            win->touchIndex   = -1;
          }
        }
        break;
        
      case ATEV_MOUSEMV: {
          if (win->touchIndex != -1) {
            ACONTROLP ctl = (ACONTROLP) win->controls[win->touchIndex];
            
            if (ctl->oninput != NULL) {
              msg             = ctl->oninput((void *)ctl, action, &atev);
            }
          }
        }
        break;
    }
    
    if (aw_gm(msg) == 200) {
      if (!atev.d) {
        if (!on_dialog_window) {
          byte resmenu = aw_showmenu(win);
          
          if (resmenu == 2) {
            msg = aw_msg(4, 0, 0, 0);
          }
          else if (resmenu == 3) {
            msg = aw_msg(7, 0, 0, 0);
          }
        }
        else if (on_dialog_window == 2) {
          msg = aw_msg(5, 0, 0, 0);
        }
      }
    }
    
    if (aw_gd(msg) == 1) {
      aw_draw(win);
    }
    
    if (aw_gm(msg) != 0) {
      return msg;
    }
  }
  
  return msg;
}
CANVAS * aw_muteparent(AWINDOWP win) {
  if (win == NULL) {
    //-- Set Temporary
    CANVAS * tmpbg = (CANVAS *) malloc(sizeof(CANVAS));
    ag_canvas(tmpbg, agw(), agh());
    ag_draw(tmpbg, agc(), 0, 0);
    return tmpbg;
  }
  else {
    win->isActived = 0;
    return NULL;
  }
}
CANVAS * aw_maskparent() {
  CANVAS * tmpbg = (CANVAS *) malloc(sizeof(CANVAS));
  ag_canvas(tmpbg, agw(), agh());
  ag_draw(tmpbg, agc(), 0, 0);
  ag_rectopa(tmpbg, 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);
  ag_draw(agc(), tmpbg, 0, 0);
  return tmpbg;
}
void aw_unmuteparent(AWINDOWP win, CANVAS * p) {
  if (win == NULL) {
    if (p != NULL) {
      if (p->w == agw() && p->h == agh()) {
        ag_draw(NULL, p, 0, 0);
        ag_sync();
      }
      ag_ccanvas(p);
      free(p);
    }
  }
  else {
    if (p != NULL) {
      ag_ccanvas(p);
      free(p);
    }
    
    win->isActived = 1;
    if (win->c.w == agw() && win->c.h == agh()) {
      ag_draw(NULL, &win->c, 0, 0);
      ag_sync();
    }
  }
}
void aw_unmaskparent(AWINDOWP win, CANVAS * p, CANVAS * maskc, int x, int y, int w, int h) {
  if (maskc != NULL) {
    CANVAS * wincanvas = NULL;
    
    if (win == NULL) {
      if (p != NULL) {
        wincanvas = p;
      }
      else {
        if (maskc != NULL) {
          ag_ccanvas(maskc);
          free(maskc);
        }
        
        aw_unmuteparent(win, p);
        return;
      }
    }
    else {
      wincanvas = &win->c;
    }
    
    int fadesz = (strcmp(aui_get_user_transition(), "none") == 0) ? 0 : acfg()->fadeframes;
    
    if (fadesz > 0) {
      //-- Smooth time-based dialog dismiss (single reused canvas)
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, w, h);
      ag_draw(&cbg, agc(), 0, 0);
      int xc = w / 2;
      int yc = h / 2;
      long long t0 = aw_now_us();
      const long long dur_us = 130000LL;
      while (1) {
        long long f0 = aw_now_us();
        long long elapsed = f0 - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float u = (float) elapsed / (float) dur_us;
        float inv = 1.0f - u;
        float ease = inv * inv; /* smooth ease-in shrink */
        float sc = 0.86f + (0.14f * ease);
        int wtarget = (int)((float) w * sc);
        int htarget = (int)((float) h * sc);
        if (wtarget < 2) wtarget = 2;
        if (htarget < 2) htarget = 2;
        byte alpha = (byte)(ease * 255.0f);
        ag_draw_ex(&tmpb, maskc, 0, 0, x, y, w, h);
        ag_draw_strecth_ex(
          &tmpb,
          &cbg,
          xc - wtarget / 2, yc - htarget / 2, wtarget, htarget,
          x, y, w, h, alpha, 1
        );
        ag_draw(NULL, &tmpb, x, y);
        ag_sync();
        aw_anim_pace(f0);
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
    }
    
    ag_ccanvas(maskc);
    free(maskc);
    aw_unmuteparent(win, p);
  }
  else {
    aw_unmuteparent(win, p);
  }
}

