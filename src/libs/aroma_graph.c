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
 * Graph, Framebuffer, Color Calculators, Canvas, and Drawings
 *
 */

#include <signal.h>
#include <fcntl.h>
#include <time.h>
#include <linux/fb.h>
#include <sys/mman.h>
#include <pthread.h>
#include "../aroma.h"

extern unsigned char ag_drm_init(int * out_w, int * out_h, int * out_pitch, unsigned char ** out_map, unsigned char * out_shifts);
extern unsigned char * ag_drm_backbuf(void);
extern int ag_drm_vrefresh(void);
extern void ag_drm_flush(void);
extern void ag_drm_close(void);

static long long ag_now_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ((long long) ts.tv_sec * 1000000LL) + ((long long) ts.tv_nsec / 1000LL);
}

/*****************************[ GLOBAL VARIABLES ]*****************************/
static int                             ag_fb   = -1;      //-- FrameBuffer Handler
static byte                            ag_display_backend = 0; //-- 0=none, 1=fbdev, 2=drm, 3=android
static dword                           ag_fbsz = 0;
static word              *             ag_fbuf = NULL;    //-- FrameBuffer Direct Memory
static byte              *             ag_fbuf32 = NULL;
static word              *             ag_b = NULL;       //-- FrameBuffer Cache Memory
static dword             *             ag_bf32 = NULL;
static word              *             ag_bz = NULL;      //-- FrameBuffer Cache Memory (16-bit fbdev)
static dword             *             ag_bz32 = NULL;
static color             *             ag_prev32 = NULL;  //-- Previous Presented 32-bit ARGB8888 Frame (for fast fades)
static CANVAS                          ag_c;              //-- FrameBuffer Main Canvas
/* Previous-frame dirty rect for double-buffered DRM/Android backbuffer coherence */
static int                             ag_prev_dx1 = 0, ag_prev_dy1 = 0, ag_prev_dx2 = 0, ag_prev_dy2 = 0;
static byte                            ag_prev_dirty = 0;
static int                             ag_force_full_frames = 0;
static pthread_mutex_t                 ag_sync_mutex = PTHREAD_MUTEX_INITIALIZER;
static CANVAS                          ag_recovery;    //-- Saved Recovery Screen
static struct fb_fix_screeninfo        ag_fbf;         //-- FrameBuffer Info
static struct fb_var_screeninfo        ag_fbv;
static byte                            ag_32;          //-- FrameBuffer Type 32/16bit
static pthread_t                       ag_pthread;     //-- FrameBuffer Thread Variables
static byte                            ag_isrun;
static byte                            ag_16strd;
static int                             ag_16w;
static PNGFONTS                        AG_SMALL_FONT;  //-- Fonts Variables
static PNGFONTS                        AG_BIG_FONT;
static byte                            AG_SMALL_FONT_FT = 0; //-- Small Font is Freetype
static byte                            AG_BIG_FONT_FT = 0;  //-- Big Font is Freetype
static int                             ag_dp;          //-- Device Pixel
static int                             ag_base_dp = 0; //-- Unscaled balanced DP
static int                             ag_ui_scale_pct = 100; //-- User UI scale (%)
static byte                            agclp;
static byte                            ag_font_onload = 0;
static byte                            ag_oncopybusy = 0;
static int                             ag_caret[4] = {0, 0, 0, 0}; //-- Caret, x,y,h,status
static int                             screenshoot_cnt = 1;
/*
 RG B0 RG B0
 B0 RG B0 RG


 R0 GB R0
 GB R0 GB
*/
static const byte dither_tresshold_r[64] = {
  1, 7, 3, 5, 0, 8, 2, 6,
  7, 1, 5, 3, 8, 0, 6, 2,
  3, 5, 0, 8, 2, 6, 1, 7,
  5, 3, 8, 0, 6, 2, 7, 1,
  0, 8, 2, 6, 1, 7, 3, 5,
  8, 0, 6, 2, 7, 1, 5, 3,
  2, 6, 1, 7, 3, 5, 0, 8,
  6, 2, 7, 1, 5, 3, 8, 0
};
static const byte dither_tresshold_g[64] = {
  1, 3, 2, 2, 3, 1, 2, 2,
  2, 2, 0, 4, 2, 2, 4, 0,
  3, 1, 2, 2, 1, 3, 2, 2,
  2, 2, 4, 0, 2, 2, 0, 4,
  1, 3, 2, 2, 3, 1, 2, 2,
  2, 2, 0, 4, 2, 2, 4, 0,
  3, 1, 2, 2, 1, 3, 2, 2,
  2, 2, 4, 0, 2, 2, 0, 4
};
static const byte dither_tresshold_b[64] = {
  5, 3, 8, 0, 6, 2, 7, 1,
  3, 5, 0, 8, 2, 6, 1, 7,
  8, 0, 6, 2, 7, 1, 5, 3,
  0, 8, 2, 6, 1, 7, 3, 5,
  6, 2, 7, 1, 5, 3, 8, 0,
  2, 6, 1, 7, 3, 5, 0, 8,
  7, 1, 5, 3, 8, 0, 6, 2,
  1, 7, 3, 5, 0, 8, 2, 6
};
/*
static const byte dither_tresshold_r[64]={
   0, 6, 2, 8, 0, 6, 2, 8,
   4, 2, 6, 4, 4, 2, 6, 4,
   1, 7, 1, 7, 1, 7, 1, 7,
   5, 3, 5, 3, 5, 3, 5, 3,
   0, 6, 2, 8, 0, 6, 2, 8,
   4, 2, 6, 4, 4, 2, 6, 4,
   1, 7, 1, 7, 1, 7, 1, 7,
   5, 3, 5, 3, 5, 3, 5, 3
};
static const byte dither_tresshold_g[64]={
   0, 3, 1, 4, 0, 3, 1, 4,
   2, 1, 3, 2, 2, 1, 3, 2,
   1, 4, 0, 3, 1, 4, 0, 3,
   3, 2, 2, 1, 3, 2, 2, 1,
   0, 3, 1, 4, 0, 3, 1, 4,
   2, 1, 3, 2, 2, 1, 3, 2,
   1, 4, 0, 3, 1, 4, 0, 3,
   3, 2, 2, 1, 3, 2, 2, 1
};
static const byte dither_tresshold_b[64]={
   0, 6, 2, 8, 0, 6, 2, 8,
   4, 2, 6, 4, 4, 2, 6, 4,
   1, 7, 1, 7, 1, 7, 1, 7,
   5, 3, 5, 3, 5, 3, 5, 3,
   0, 6, 2, 8, 0, 6, 2, 8,
   4, 2, 6, 4, 4, 2, 6, 4,
   1, 7, 1, 7, 1, 7, 1, 7,
   5, 3, 5, 3, 5, 3, 5, 3
};
*/
static int colorspace_positions[4] = {0, 0, 0, 0};
static int ag_rot = 0; /* Full screen rotation: 0, 90, 180, 270 deg clockwise */
int * ag_getcolorspace() {
  return colorspace_positions;
}
void ag_changecolorspace(int r, int g, int b, int a) {
  if (ag_32) {
    //-- Try Force 32bit standard color mode
    colorspace_positions[0] = r;
    colorspace_positions[1] = g;
    colorspace_positions[2] = b;
    colorspace_positions[3] = a;
    ag_blank(NULL); //-- 32bit Use Blank
    int x, y;
    
    for (y = 0; y < ag_fbv.yres; y++) {
      int yp = y * ag_fbv.xres;
      int yd = (ag_fbf.line_length * y);
      
      for (x = 0; x < ag_fbv.xres; x++) {
        int xy = yp + x;
        int dxy = yd + (x * agclp);
        ag_bf32[xy] = ag_rgb32(
                        ag_fbuf32[dxy + (colorspace_positions[0] >> 3)],
                        ag_fbuf32[dxy + (colorspace_positions[1] >> 3)],
                        ag_fbuf32[dxy + (colorspace_positions[2] >> 3)]);
        ag_setpixel(&ag_c, x, y, (color) ag_bf32[xy]);
      }
    }
    ag_mark_dirty_all(&ag_c);
  }
}
color ag_dodither_rgb(int x, int y, byte sr, byte sg, byte sb) {
  (void) x; (void) y;
  return ag_rgb(sr, sg, sb);
}
color ag_dodither(int x, int y, dword col) {
  (void) x; (void) y;
  return ((color) col) | 0xFF000000U;
}

/* ---- Dirty-Rect Tracking Helpers ---------------------------------------- */
void ag_mark_dirty(CANVAS * c, int x, int y, int w, int h) {
  if (c == NULL) {
    c = &ag_c;
  }
  if (w <= 0 || h <= 0 || c->w <= 0 || c->h <= 0) {
    return;
  }
  int x1 = (x < 0) ? 0 : x;
  int y1 = (y < 0) ? 0 : y;
  int x2 = x + w;
  int y2 = y + h;
  if (x2 > c->w) x2 = c->w;
  if (y2 > c->h) y2 = c->h;
  if (x1 >= x2 || y1 >= y2) {
    return;
  }
  if (!c->dirty) {
    c->dirty_x1 = x1;
    c->dirty_y1 = y1;
    c->dirty_x2 = x2;
    c->dirty_y2 = y2;
    c->dirty    = 1;
  }
  else {
    if (x1 < c->dirty_x1) c->dirty_x1 = x1;
    if (y1 < c->dirty_y1) c->dirty_y1 = y1;
    if (x2 > c->dirty_x2) c->dirty_x2 = x2;
    if (y2 > c->dirty_y2) c->dirty_y2 = y2;
  }
}

void ag_mark_dirty_all(CANVAS * c) {
  if (c == NULL) {
    c = &ag_c;
  }
  c->dirty_x1 = 0;
  c->dirty_y1 = 0;
  c->dirty_x2 = c->w;
  c->dirty_y2 = c->h;
  c->dirty    = (c->w > 0 && c->h > 0) ? 1 : 0;
}

void ag_clear_dirty(CANVAS * c) {
  if (c == NULL) {
    c = &ag_c;
  }
  c->dirty    = 0;
  c->dirty_x1 = 0;
  c->dirty_y1 = 0;
  c->dirty_x2 = 0;
  c->dirty_y2 = 0;
}

/****************************[ DECLARED FUNCTIONS ]*****************************/
static void * ag_thread(void * cookie);
static inline byte * ag_target_fb32(void);
void ag_refreshrate();

/*******************[ CALCULATING 32-BIT ARGB8888 COLOR ]**********************/
colorpair ag_calchighlight(color c1, color c2) {
  color vc1 = ag_calculatealpha(c1, AG_COLOR_WHITE, 40);
  color vc2 = ag_calculatealpha(ag_calculatealpha(c1, c2, 110), AG_COLOR_WHITE, 20);
  return AG_PACK_COLORPAIR(vc1, vc2);
}
colorpair ag_calcpushlight(color c1, color c2) {
  color vc1 = ag_calculatealpha(c1, AG_COLOR_WHITE, 20);
  color vc2 = ag_calculatealpha(ag_calculatealpha(c1, c2, 100), AG_COLOR_WHITE, 10);
  return AG_PACK_COLORPAIR(vc1, vc2);
}
color ag_calpushad(color c_g) {
  byte sg_r = (byte) ((ag_r(c_g) * 154) >> 8);
  byte sg_g = (byte) ((ag_g(c_g) * 154) >> 8);
  byte sg_b = (byte) ((ag_b(c_g) * 154) >> 8);
  return ag_rgb(sg_r, sg_g, sg_b);
}
color ag_calculatecontrast(color c, float intensity) {
  return ag_rgb(
           (byte) min(ag_r(c) * intensity, 255),
           (byte) min(ag_g(c) * intensity, 255),
           (byte) min(ag_b(c) * intensity, 255)
         );
}
//-- Fast exact 8-bit SWAR Alpha Blend (ARGB8888)
color ag_calculatealpha(color dcl, color scl, byte l) {
  if (scl == dcl || l == 255) {
    return scl | 0xFF000000U;
  }
  if (l == 0) {
    return dcl | 0xFF000000U;
  }
  uint32_t na = (uint32_t) l + ((uint32_t) l >> 7);
  uint32_t fa = 256u - na;
  uint32_t rb = (((dcl & 0x00FF00FFu) * fa) + ((scl & 0x00FF00FFu) * na)) >> 8;
  uint32_t g  = (((dcl & 0x0000FF00u) * fa) + ((scl & 0x0000FF00u) * na)) >> 8;
  return 0xFF000000u | (rb & 0x00FF00FFu) | (g & 0x0000FF00u);
}
dword ag_calculatealpha32(dword dcl, dword scl, byte l) {
  return (dword) ag_calculatealpha((color) dcl, (color) scl, l);
}
dword ag_calculatealphaTo32(color dcl, color scl, byte l) {
  return (dword) ag_calculatealpha(dcl, scl, l);
}
dword ag_calculatealpha16to32(color dcl, dword scl, byte l) {
  return (dword) ag_calculatealpha(dcl, (color) scl, l);
}

/*********************************[ FUNCTIONS ]********************************/
byte ag_backend() {
  return ag_display_backend;
}

static int ag_calc_dp(int w, int h) {
  const char * env_dp = getenv("AROMA_DP");
  if (env_dp && env_dp[0]) {
    int v = atoi(env_dp);
    if (v >= 1 && v <= 16) {
      return v;
    }
  }
  int short_side = min(w, h);
  int long_side  = max(w, h);
  int dp;
  /* Tablets / unfolded foldables (short >= 1100px and non-tall aspect <= 1.74:1)
   * have lower physical ppi than phones, scale for ~240-270dp across short side. */
  if (short_side >= 1100 && long_side > 0 && ((long long) long_side * 100LL) <= ((long long) short_side * 174LL)) {
    dp = (int) floor((double) short_side / 240.0);
  }
  else {
    dp = (int) floor((double) short_side / 160.0);
  }
  if (dp < 1) {
    dp = 1;
  }
  return dp;
}

static int ag_compute_scaled_dp(int base_dp, int pct) {
  const char * env_dp = getenv("AROMA_DP");
  if (env_dp && env_dp[0]) {
    int v = atoi(env_dp);
    if (v >= 1 && v <= 16) {
      return v;
    }
  }
  if (base_dp < 1) {
    base_dp = 1;
  }
  if (pct <= 0 || pct == 100) {
    return base_dp;
  }
  int dp = (base_dp * pct + 50) / 100;
  if (pct <= 78 && dp >= base_dp - 1 && base_dp > 3) {
    dp = base_dp - 2;
  }
  if (pct < 100 && dp >= base_dp && base_dp > 2) {
    dp = base_dp - 1;
  }
  if (pct > 100 && dp <= base_dp && base_dp < 16) {
    dp = base_dp + 1;
  }
  if (pct >= 135 && dp <= base_dp + 1 && base_dp + 2 <= 16) {
    dp = base_dp + 2;
  }
  if (pct >= 155 && dp <= base_dp + 2 && base_dp + 3 <= 16) {
    dp = base_dp + 3;
  }
  if (dp < 2) dp = 2;
  if (dp > 16) dp = 16;
  return dp;
}

int ag_get_base_dp(void) {
  if (ag_base_dp > 0) return ag_base_dp;
  return (ag_dp > 0) ? ag_dp : 3;
}

int ag_get_ui_scale(void) {
  return ag_ui_scale_pct;
}

int ag_calc_scaled_dp(int pct) {
  return ag_compute_scaled_dp(ag_get_base_dp(), pct);
}

void ag_set_ui_scale(int pct) {
  if (pct < 60 || pct > 200) {
    pct = 100;
  }
  ag_ui_scale_pct = pct;
  if (ag_base_dp > 0) {
    ag_dp = ag_compute_scaled_dp(ag_base_dp, ag_ui_scale_pct);
  }
}

static byte ag_init_fbdev() {
  const char * fb_paths[2] = { AROMA_FRAMEBUFFER, AROMA_FRAMEBUFFER_ALT };
  int i;
  for (i = 0; i < 2; i++) {
    ag_fb = open(fb_paths[i], O_RDWR, 0);
    if (ag_fb >= 0) {
      break;
    }
  }
  if (ag_fb < 0) {
    return 0;
  }

  if (ioctl(ag_fb, FBIOGET_FSCREENINFO, &ag_fbf) != 0 ||
      ioctl(ag_fb, FBIOGET_VSCREENINFO, &ag_fbv) != 0 ||
      ag_fbv.xres == 0 || ag_fbv.yres == 0 || ag_fbf.smem_len == 0) {
    close(ag_fb);
    ag_fb = -1;
    return 0;
  }

  ag_canvas(&ag_c, ag_fbv.xres, ag_fbv.yres);
  ag_prev32 = (color *) calloc((size_t) ag_fbv.xres * (size_t) ag_fbv.yres, sizeof(color));
  ag_base_dp = ag_calc_dp((int) ag_fbv.xres, (int) ag_fbv.yres);
  ag_dp      = ag_compute_scaled_dp(ag_base_dp, ag_ui_scale_pct);
  agclp   = (ag_fbv.bits_per_pixel >> 3);
  if (agclp == 0) {
    agclp = 4;
  }
  ag_fbsz = (ag_fbv.xres * ag_fbv.yres * ((agclp == 3) ? 4 : agclp));

  if (ag_fbv.bits_per_pixel == 16) {
    ag_32   = 0;
    ag_fbuf = (word *) mmap(0, ag_fbf.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, ag_fb, 0);
    if (ag_fbuf == MAP_FAILED) {
      ag_fbuf = NULL;
      ag_ccanvas(&ag_c);
      close(ag_fb);
      ag_fb = -1;
      return 0;
    }
    ag_b  = (word *) malloc(ag_fbsz);
    ag_bz = (word *) malloc(ag_fbsz);
    ag_16strd = 0;
    ag_16w    = ag_fbf.line_length / 2;

    if (ag_16w != ag_fbv.xres) {
      if (ag_16w / 2 == ag_fbv.xres) {
        ag_fbf.line_length = ag_fbf.line_length / 2;
        ag_16strd          = 0;
        ag_16w             = ag_fbv.xres;
      }
      else {
        ag_16strd = 1;
      }
    }

    if (ag_16strd == 0) {
      memcpy(ag_b, ag_fbuf, ag_fbsz);
      int total16 = (int)(ag_fbv.xres * ag_fbv.yres);
      int k;
      for (k = 0; k < total16; k++) {
        ag_c.data[k] = ag_16to32(ag_fbuf[k]);
      }
    }
    else {
      int x, y;
      for (y = 0; y < ag_fbv.yres; y++) {
        int yp = y * ag_fbv.xres;
        int yd = (ag_16w * y);
        for (x = 0; x < ag_fbv.xres; x++) {
          int xy = yp + x;
          int dxy = yd + x;
          ag_b[xy] = ag_fbuf[dxy];
          ag_setpixel(&ag_c, x, y, ag_16to32(ag_b[xy]));
        }
      }
    }
    ag_mark_dirty_all(&ag_c);
  }
  else {
    ag_32     = 1;
    ag_fbuf32 = (byte *) mmap(0, ag_fbf.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, ag_fb, 0);
    if (ag_fbuf32 == MAP_FAILED) {
      ag_fbuf32 = NULL;
      ag_ccanvas(&ag_c);
      close(ag_fb);
      ag_fb = -1;
      return 0;
    }
    ag_bf32 = (dword *) malloc(ag_fbsz);
    ag_bz32 = (dword *) malloc(ag_fbsz);
    memset(ag_bf32, 0, ag_fbsz);

    if (ag_fbv.red.length == 8 && ag_fbv.green.length == 8 && ag_fbv.blue.length == 8) {
      colorspace_positions[0] = ag_fbv.red.offset;
      colorspace_positions[1] = ag_fbv.green.offset;
      colorspace_positions[2] = ag_fbv.blue.offset;
      colorspace_positions[3] = (ag_fbv.transp.length == 8) ? ag_fbv.transp.offset : 24;
    }
    else {
      colorspace_positions[0] = 16;
      colorspace_positions[1] = 8;
      colorspace_positions[2] = 0;
      colorspace_positions[3] = 24;
    }

    ag_blank(NULL);
    int x, y;
    for (y = 0; y < ag_fbv.yres; y++) {
      int yp = y * ag_fbv.xres;
      int yd = (ag_fbf.line_length * y);
      for (x = 0; x < ag_fbv.xres; x++) {
        int xy = yp + x;
        int dxy = yd + (x * agclp);
        ag_bf32[xy] = ag_rgb32(
                        ag_fbuf32[dxy + (colorspace_positions[0] >> 3)],
                        ag_fbuf32[dxy + (colorspace_positions[1] >> 3)],
                        ag_fbuf32[dxy + (colorspace_positions[2] >> 3)]);
        ag_setpixel(&ag_c, x, y, (color) ag_bf32[xy]);
      }
    }
    ag_mark_dirty_all(&ag_c);
  }

  ag_display_backend = 1;
  return 1;
}

static byte ag_init_drm() {
  int w = 0, h = 0, pitch = 0;
  byte * map = NULL;
  byte shifts[4] = {16, 8, 0, 24};
  if (!ag_drm_init(&w, &h, &pitch, &map, shifts)) {
    return 0;
  }

  memset(&ag_fbf, 0, sizeof(ag_fbf));
  memset(&ag_fbv, 0, sizeof(ag_fbv));
  ag_fbv.xres           = (uint32_t) w;
  ag_fbv.yres           = (uint32_t) h;
  ag_fbv.bits_per_pixel = 32;
  ag_fbf.line_length    = (uint32_t) pitch;
  ag_fbf.smem_len       = (uint32_t) (pitch * h);

  ag_32     = 1;
  agclp     = 4;
  ag_fbsz   = (dword)(w * h * 4);
  ag_fbuf32 = map;
  ag_bf32   = (dword *) malloc(ag_fbsz);
  ag_bz32   = (dword *) malloc(ag_fbsz);
  memset(ag_bf32, 0, ag_fbsz);
  memset(ag_bz32, 0, ag_fbsz);

  colorspace_positions[0] = shifts[0];
  colorspace_positions[1] = shifts[1];
  colorspace_positions[2] = shifts[2];
  colorspace_positions[3] = shifts[3];

  ag_canvas(&ag_c, w, h);
  ag_prev32 = (color *) calloc((size_t) w * (size_t) h, sizeof(color));
  ag_base_dp = ag_calc_dp(w, h);
  ag_dp      = ag_compute_scaled_dp(ag_base_dp, ag_ui_scale_pct);
  ag_blank(NULL);
  ag_display_backend = 2;
  return 1;
}

static byte ag_init_android() {
  int w = 0, h = 0, pitch = 0;
  byte * map = NULL;
  byte shifts[4] = {0, 8, 16, 24};
  if (!ag_android_init(&w, &h, &pitch, &map, shifts)) {
    return 0;
  }

  memset(&ag_fbf, 0, sizeof(ag_fbf));
  memset(&ag_fbv, 0, sizeof(ag_fbv));
  ag_fbv.xres           = (uint32_t) w;
  ag_fbv.yres           = (uint32_t) h;
  ag_fbv.bits_per_pixel = 32;
  ag_fbf.line_length    = (uint32_t) pitch;
  ag_fbf.smem_len       = (uint32_t) (pitch * h);

  ag_32     = 1;
  agclp     = 4;
  ag_fbsz   = (dword)(w * h * 4);
  ag_fbuf32 = map;
  ag_bf32   = (dword *) malloc(ag_fbsz);
  ag_bz32   = (dword *) malloc(ag_fbsz);
  memset(ag_bf32, 0, ag_fbsz);
  memset(ag_bz32, 0, ag_fbsz);

  colorspace_positions[0] = shifts[0];
  colorspace_positions[1] = shifts[1];
  colorspace_positions[2] = shifts[2];
  colorspace_positions[3] = shifts[3];

  ag_canvas(&ag_c, w, h);
  ag_prev32 = (color *) calloc((size_t) w * (size_t) h, sizeof(color));
  ag_base_dp = ag_calc_dp(w, h);
  ag_dp      = ag_compute_scaled_dp(ag_base_dp, ag_ui_scale_pct);
  ag_blank(NULL);
  ag_display_backend = 3;
  return 1;
}

//-- INITIALIZING AMARULLZ GRAPHIC
byte ag_init() {
  if (ag_display_backend != 0) {
    return 0;
  }

  const char * pref = getenv("AROMA_DISPLAY");
  byte ok = 0;
  if (pref && strcmp(pref, "android") == 0) {
    ok = ag_init_android();
  }
  else if (pref && strcmp(pref, "drm") == 0) {
    ok = ag_init_drm();
    if (!ok) {
      ok = ag_init_fbdev();
    }
  }
  else if (pref && strcmp(pref, "fbdev") == 0) {
    ok = ag_init_fbdev();
  }
  else if (ag_android_is_booted_env()) {
    /* Booted Android (BOOTMODE=1): SurfaceFlinger owns DRM/fbdev; use SurfaceControl bridge */
    ok = ag_init_android();
  }
  else {
    ok = ag_init_fbdev();
    if (!ok) {
      ok = ag_init_drm();
    }
  }

  if (!ok) {
    LOGE("GRAPH ERROR: No display backend (fbdev/DRM/Android SurfaceControl) could be initialized\n");
    return 0;
  }

  ag_canvas(&ag_recovery, ag_c.w, ag_c.h);
  ag_draw(&ag_recovery, &ag_c, 0, 0);
  if (ag_rot != 0) {
    ag_c.w = agw();
    ag_c.h = agh();
    ag_blank(&ag_c);
  }
  //-- Refresh Draw Lock Thread
  ag_isrun = 1;
  pthread_create(&ag_pthread, NULL, ag_thread, NULL);
  //-- Init FreeType
  LOGS("Opening Freetype\n");
  aft_open();
  return 1;
}
void ag_close_thread() {
  ag_isrun = 0;
  pthread_join(ag_pthread, NULL);
  // pthread_detach(ag_pthread);
}
color aAlphaB(color scl, byte l) {
  if (l == 0) {
    return AG_COLOR_BLACK;
  }
  else if (l == 255) {
    return scl | 0xFF000000U;
  }
  uint32_t na = (uint32_t) l + ((uint32_t) l >> 7);
  uint32_t rb = ((scl & 0x00FF00FFu) * na) >> 8;
  uint32_t g  = ((scl & 0x0000FF00u) * na) >> 8;
  return 0xFF000000u | (rb & 0x00FF00FFu) | (g & 0x0000FF00u);
}
byte ag_draw_strecth(CANVAS * d,
                     CANVAS * s,
                     int dx,
                     int dy,
                     int dw,
                     int dh,
                     int sx,
                     int sy,
                     int sw,
                     int sh) {
  if (d == NULL) {
    d = agc();
  }
  
  if (s == NULL) {
    return 0;
  }
  
  if ((dh < 1) || (dw < 1) || (sh < 1) || (sw < 1)) {
    return 0;
  }
  
  if ((sx >= s->w) || (sy >= s->h)) {
    return 0;
  }
  
  if (sx + sw > s->w) {
    sw = s->w - sx;
  }
  
  if (sy + sh > s->h) {
    sh = s->h - sy;
  }
  
  int x_ratio = (int)((sw << 16) / dw) + 1;
  int y_ratio = (int)((sh << 16) / dh) + 1;
  int x2, y2;
  int i, j;
  
  for (i = 0; i < dh; i++) {
    color * t = d->data + (i + dy) * d->w + dx;
    y2        = ((i * y_ratio) >> 16);
    color * p = s->data + (y2 + sy) * s->w + sx;
    int rat = 0;
    
    for (j = 0; j < dw; j++) {
      x2   = (rat >> 16);
      *t++ = p[x2];
      rat += x_ratio;
    }
  }
  ag_mark_dirty(d, dx, dy, dw, dh);
  return 1;
}
byte ag_draw_strecth_ex(
  CANVAS * d,
  CANVAS * s,
  int dx,
  int dy,
  int dw,
  int dh,
  int sx,
  int sy,
  int sw,
  int sh,
  byte alpha,
  byte withdest
) {
  if (d == NULL) {
    d = agc();
  }
  
  if (s == NULL) {
    return 0;
  }
  
  if ((dh < 1) || (dw < 1) || (sh < 1) || (sw < 1)) {
    return 0;
  }
  
  if ((sx < 0) || (sy < 0) || (sx >= s->w) || (sy >= s->h)) {
    return 0;
  }
  
  if (sx + sw > s->w) {
    sw = s->w - sx;
  }
  
  if (sy + sh > s->h) {
    sh = s->h - sy;
  }
  
  int i_start = (dy < 0) ? -dy : 0;
  int i_end   = (dy + dh > d->h) ? (d->h - dy) : dh;
  int j_start = (dx < 0) ? -dx : 0;
  int j_end   = (dx + dw > d->w) ? (d->w - dx) : dw;
  if (i_start >= i_end || j_start >= j_end) {
    return 0;
  }
  
  int x_ratio = (int)((sw << 16) / dw) + 1;
  int y_ratio = (int)((sh << 16) / dh) + 1;
  int x2, y2;
  int i, j;
  
  for (i = i_start; i < i_end; i++) {
    color * t = d->data + (i + dy) * d->w + (dx + j_start);
    y2        = ((i * y_ratio) >> 16);
    if (y2 >= sh) y2 = sh - 1;
    color * p = s->data + (y2 + sy) * s->w + sx;
    int rat = j_start * x_ratio;
    
    if (withdest) {
      for (j = j_start; j < j_end; j++) {
        x2 = (rat >> 16);
        if (x2 >= sw) x2 = sw - 1;
        *t = ag_calculatealpha(*t, p[x2], alpha);
        t++;
        rat += x_ratio;
      }
    }
    else {
      for (j = j_start; j < j_end; j++) {
        x2 = (rat >> 16);
        if (x2 >= sw) x2 = sw - 1;
        *t++ = aAlphaB(p[x2], alpha);
        rat += x_ratio;
      }
    }
  }
  ag_mark_dirty(d, dx + j_start, dy + i_start, j_end - j_start, i_end - i_start);
  return 1;
}

byte ag_draw_opa(
  CANVAS * d,
  CANVAS * s,
  int dx,
  int dy,
  byte alpha,
  byte withdest
) {
  if (s == NULL) {
    return 0;
  }
  
  if (d == NULL) {
    d = &ag_c;
  }
  
  dx = 0 - dx;
  dy = 0 - dy;
  int sx = (dx >= 0) ? 0 : -dx;
  int sy = (dy >= 0) ? 0 : -dy;
  dx     = (dx >= 0) ? dx : 0;
  dy     = (dy >= 0) ? dy : 0;
  int sw = s->w - sx;
  int sh = s->h - sy;
  sw = (sw > s->w) ? s->w : sw;
  sh = (sh > s->h) ? s->h : sh;
  sw = (dx + sw > d->w) ? d->w - dx : sw;
  sh = (dy + sh > d->h) ? d->h - dy : sh;
  int x, y;
  
  for (y = 0; y < sh; y++) {
    color * t = d->data + (y + sy) * d->w + sx;
    color * p = s->data + (y + dy) * s->w + dx;
    
    if (withdest) {
      for (x = 0; x < sw; x++) {
        *t = ag_calculatealpha(*t, *p++, alpha);
        t++;
      }
    }
    else {
      for (x = 0; x < sw; x++) {
        *t++ = aAlphaB(*p++, alpha);
      }
    }
  }
  ag_mark_dirty(d, sx, sy, sw, sh);
  return 1;
}

//-- RELEASE AMARULLZ GRAPHIC
void ag_close() {
  if (ag_display_backend != 0) {
    if (ag_rot != 0) {
      ag_set_rotation(0);
    }
    int fadesz = (ag_display_backend == 3) ? 0 : acfg()->fadeframes;
    
    if (fadesz > 0) {
      CANVAS cbg;
      CANVAS tmpb;
      ag_canvas(&cbg, agw(), agh());
      ag_canvas(&tmpb, agw(), agh());
      ag_draw(&cbg, agc(), 0, 0);
      int xc = agw() / 2;
      int yc = agh() / 2;
      long long t0 = ag_now_us();
      const long long dur_us = 150000LL;
      while (1) {
        long long elapsed = ag_now_us() - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float u = (float) elapsed / (float) dur_us;
        float inv = 1.0f - u;
        float ease = inv * inv; /* smooth ease-in shrink */
        byte scale = (byte) (ease * 255.0f);
        if (scale < 1) {
          scale = 1;
        }
        int wtarget = (agw() * scale) >> 8;
        int htarget = (agh() * scale) >> 8;
        if (wtarget < 2) wtarget = 2;
        if (htarget < 2) htarget = 2;
        ag_draw(&tmpb, &ag_recovery, 0, 0);
        ag_draw_strecth_ex(
          &tmpb,
          &cbg,
          xc - wtarget / 2, yc - htarget / 2, wtarget, htarget,
          0, 0, agw(), agh(), scale, 1
        );
        ag_draw(NULL, &tmpb, 0, 0);
        ag_sync();
        if (ag_display_backend != 2 && ag_display_backend != 3) {
          usleep(8000);
        }
      }
      ag_ccanvas(&tmpb);
      ag_ccanvas(&cbg);
    }
    
    if (ag_display_backend != 3) {
      ag_draw(&ag_c, &ag_recovery, 0, 0);
      ag_sync();
    }
    ag_ccanvas(&ag_recovery);
  }
  
  if (ag_32 == 1) {
    if (ag_bf32 != NULL) {
      free(ag_bf32);
      ag_bf32 = NULL;
    }
    
    if (ag_bz32 != NULL) {
      free(ag_bz32);
      ag_bz32 = NULL;
    }
    
    if (ag_display_backend == 1 && ag_fbuf32 != NULL) {
      munmap(ag_fbuf32, ag_fbf.smem_len);
    }
    ag_fbuf32 = NULL;
  }
  else {
    if (ag_b != NULL) {
      free(ag_b);
      ag_b = NULL;
    }
    
    if (ag_bz != NULL) {
      free(ag_bz);
      ag_bz = NULL;
    }
    
    if (ag_display_backend == 1 && ag_fbuf != NULL) {
      munmap(ag_fbuf, ag_fbf.smem_len);
    }
    ag_fbuf = NULL;
  }
  
  //-- Cleanup Canvas & Display Backend
  if (ag_prev32 != NULL) {
    free(ag_prev32);
    ag_prev32 = NULL;
  }
  ag_prev_dirty = 0;
  ag_ccanvas(&ag_c);
  if (ag_display_backend == 3) {
    ag_android_close();
  }
  else if (ag_display_backend == 2) {
    ag_drm_close();
  }
  else if (ag_fb >= 0) {
    close(ag_fb);
  }
  ag_fb = -1;
  ag_display_backend = 0;
  //-- Cleanup Freetype
  LOGS("Closing Freetype\n");
  aft_close();
}

//-- Draw Main Canvas Into FrameBuffer
byte ag_isbusy  = 0;
byte ag_refreshlock = 0;
int  ag_busypos = 0;
int  ag_busywinW = 0;
long ag_lastbusy = 0;

//-- Refresh Thread
static void * ag_thread(void * cookie) {
  int wake_ticks = 0;
  while (ag_isrun) {
    if (ag_display_backend == 3) {
      if (++wake_ticks >= 40) { /* ~5s periodic keep-awake even when idle or installing */
        wake_ticks = 0;
        ag_android_keep_awake();
      }
    }
    if (ag_isbusy != 2) {
      if (!ag_refreshlock && (ag_isbusy != 0 || ag_caret[2] > 0)) {
        ag_caret[3] = (ag_caret[3]) ? 0 : 1;
        ag_refreshrate();
      }
      
      usleep(132800);
    }
    else {
      ag_refreshrate();
      usleep(66400);
    }
  }
  
  return NULL;
}


//-- Sync Display
void ag_copybusy(char * wait) {
  CANVAS tmpc;
  ag_canvas(&tmpc, agw(), agh());
  ag_draw(&tmpc, &ag_c, 0, 0);
  ag_rectopa(&tmpc, 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);
  
  if (!(ag_fontready(0))) {
    ag_ccanvas(&tmpc);
    return;
  }
  
  ag_oncopybusy = 1;
  //char * wait = "Please Wait...";
  int pad     = agdp() * 50;
  int txtW    = ag_txtwidth(wait, 0);
  int txtH    = ag_fontheight(0);
  int txtX    = (agw() / 2) - (txtW / 2);
  int txtY    = (agh() / 2) - (txtH / 2) - (agdp() * 2);
  int winH    = txtH + (pad * 2);
  int winY    = (agh() / 2) - (winH / 2);
  int winH2   = winH / 2;
  ag_busywinW = agw() / 3;
  int i;
  
  for (i = 0; i < winH; i++) {
    int alp;
    
    if (i < winH2) {
      alp = ((i * 255) / winH2);
    }
    else {
      alp = (((winH - i) * 255) / winH2);
    }
    
    alp = min(alp, 255);
    ag_rectopa(&tmpc, 0, winY + i, agw(), 1, AG_COLOR_BLACK, alp);
  }
  
  ag_text(&tmpc, txtW, txtX, txtY, wait, AG_COLOR_WHITE, 0);
  ag_oncopybusy = 0;
  int bs_x = (agw() / 2) - (ag_busywinW / 2);
  int bs_y = (agh() / 2) + ag_fontheight(0) - (agdp() * 2);
  int bs_h = agdp() * 2;
  ag_roundgrad(&tmpc, bs_x - 3, bs_y - 3, ag_busywinW + 6, bs_h + 6, ag_rgb(140, 140, 140), ag_rgb(90, 90, 90), 3);
  ag_roundgrad(&tmpc, bs_x - 2, bs_y - 2, ag_busywinW + 4, bs_h + 4, AG_COLOR_BLACK, AG_COLOR_BLACK, 2);
  
  if (ag_32 == 1) {
    memcpy(ag_bz32, tmpc.data, (size_t) tmpc.sz);
  }
  else {
    int total16 = agw() * agh();
    int k;
    for (k = 0; k < total16; k++) {
      ag_bz[k] = ag_rgbto16(tmpc.data[k]);
    }
  }
  
  ag_ccanvas(&tmpc);
}
void ag_setbusy() {
  if (a_volkey_mode()) {
    return;
  }
  if (ag_isbusy == 0) {
    ag_isbusy   = 1;
    ag_lastbusy = alib_tick();
  }
}
void ag_setbusy_withtext(char * text) {
  if (a_volkey_mode()) {
    return;
  }
  ag_copybusy(text);
  ag_isbusy = 2;
}
void ag_busyprogress() {
  if (!ag_isbusy) {
    return;
  }
  
  ag_busypos--; //=agdp();
  
  if (ag_busypos < 0) {
    ag_busypos = ag_busywinW;
  }
  
  int bs_x = (agw() / 2) - (ag_busywinW / 2);
  int bs_y = (agh() / 2) + ag_fontheight(0) - (agdp() * 2);
  int bs_h = agdp() * 2;
  int bs_w = ag_busywinW;
  int bs_w2 = bs_w / 2;
  int x, y;
  
  if (ag_32 == 1) {
    for (x = bs_x; x < bs_x + bs_w; x++) {
      if ((x + ag_busypos) % (bs_h * 2) < bs_h) {
        int i = x - bs_x;
        int alp;
        
        if (i < bs_w2) {
          alp = ((i * 255) / bs_w2);
        }
        else {
          alp = (((bs_w - i) * 255) / bs_w2);
        }
        
        alp = min(alp, 255);
        
        for (y = bs_y; y < bs_y + bs_h; y++) {
          int px = x, py = y;
          int pw = (int) ag_fbv.xres;
          int ph = (int) ag_fbv.yres;
          if (ag_rot == 90)       { px = pw - 1 - y; py = x; }
          else if (ag_rot == 180) { px = pw - 1 - x; py = ph - 1 - y; }
          else if (ag_rot == 270) { px = y;          py = ph - 1 - x; }
          if (px < 0 || px >= pw || py < 0 || py >= ph) continue;
          int dxy = (ag_fbf.line_length * py) + (px * agclp);
          byte * dst = ag_target_fb32();
          if (dst != NULL) {
            *((dword *) (dst + dxy)) =
              (alp << colorspace_positions[0]) |
              (alp << colorspace_positions[1]) |
              (alp << colorspace_positions[2]) |
              (0xffu << colorspace_positions[3]);
          }
        }
      }
    }
  }
  else {
    for (x = bs_x; x < bs_x + bs_w; x++) {
      if ((x + ag_busypos) % (bs_h * 2) < bs_h) {
        int i = x - bs_x;
        int alp;
        
        if (i < bs_w2) {
          alp = ((i * 255) / bs_w2);
        }
        else {
          alp = (((bs_w - i) * 255) / bs_w2);
        }
        
        alp = min(alp, 255);
        
        for (y = bs_y; y < bs_y + bs_h; y++) {
          int yp = y * ag_16w;
          int xy  = yp + x;
          ag_fbuf[xy] = ag_rgbto16(ag_rgb(alp, alp, alp));
        }
      }
    }
  }
  
  if (!ag_isbusy) {
    ag_sync();
  }
}
#ifdef AROMA_HAVE_NEON
#include "neon/blt_neon.c"
#else
static void ag_neon_fill32(color * dst, color val, int n) {
  int i;
  for (i = 0; i < n; i++) dst[i] = val;
}
static void ag_neon_swizzle32_row(dword * dst, const color * src, int n,
                                  int rps, int gps, int bps, int aps) {
  int rsh = rps << 3, gsh = gps << 3, bsh = bps << 3;
  dword ash = 0xFFU << (aps << 3);
  int i;
  for (i = 0; i < n; i++) {
    color c = src[i];
    dst[i] = (((dword) ag_r(c)) << rsh) | (((dword) ag_g(c)) << gsh) | (((dword) ag_b(c)) << bsh) | ash;
  }
}
static void ag_neon_blend_const_row(color * dst, color src_col, byte alpha, int n) {
  if (alpha == 0 || n <= 0) return;
  if (alpha == 255) { ag_neon_fill32(dst, src_col | 0xFF000000U, n); return; }
  uint32_t na = (uint32_t) alpha + ((uint32_t) alpha >> 7);
  uint32_t fa = 256u - na;
  uint32_t srb = (src_col & 0x00FF00FFu) * na;
  uint32_t sgv = (src_col & 0x0000FF00u) * na;
  int i;
  for (i = 0; i < n; i++) {
    uint32_t dc = dst[i];
    uint32_t rb = (((dc & 0x00FF00FFu) * fa) + srb) >> 8;
    uint32_t g  = (((dc & 0x0000FF00u) * fa) + sgv) >> 8;
    dst[i] = 0xFF000000u | (rb & 0x00FF00FFu) | (g & 0x0000FF00u);
  }
}
static void ag_neon_blend_buf_row(color * dst, const color * prev, const color * cur,
                                  byte alpha, int n) {
  uint32_t na = (uint32_t) alpha + ((uint32_t) alpha >> 7);
  uint32_t fa = 256u - na;
  int i;
  for (i = 0; i < n; i++) {
    uint32_t d = prev[i], s = cur[i];
    if (s == d) {
      dst[i] = s | 0xFF000000u;
    } else {
      uint32_t rb = (((d & 0x00FF00FFu) * fa) + ((s & 0x00FF00FFu) * na)) >> 8;
      uint32_t g  = (((d & 0x0000FF00u) * fa) + ((s & 0x0000FF00u) * na)) >> 8;
      dst[i] = 0xFF000000u | (rb & 0x00FF00FFu) | (g & 0x0000FF00u);
    }
  }
}
static void ag_neon_argb32_to_rgb565(word * dst, const color * src, int n) {
  int i;
  for (i = 0; i < n; i++) dst[i] = ag_rgbto16(src[i]);
}
#endif

static inline byte * ag_target_fb32(void) {
  if (ag_display_backend == 2) {
    byte * back = ag_drm_backbuf();
    if (back != NULL) {
      return back;
    }
  }
  return ag_fbuf32;
}

static void ag32canvas_to_fb_rect(const color * src, int rx1, int ry1, int rx2, int ry2) {
  byte * dst = ag_target_fb32();
  if (dst == NULL || src == NULL) {
    return;
  }
  int lw = agw();
  int lh = agh();
  if (rx1 < 0) rx1 = 0;
  if (ry1 < 0) ry1 = 0;
  if (rx2 > lw) rx2 = lw;
  if (ry2 > lh) ry2 = lh;
  if (rx1 >= rx2 || ry1 >= ry2) {
    return;
  }

  int pw = (int) ag_fbv.xres;
  int ph = (int) ag_fbv.yres;
  int rsh = colorspace_positions[0];
  int gsh = colorspace_positions[1];
  int bsh = colorspace_positions[2];
  int rps = rsh >> 3;
  int gps = gsh >> 3;
  int bps = bsh >> 3;
  int aps = colorspace_positions[3] >> 3;
  dword alpha_mask = (0xffu << colorspace_positions[3]);
  int stride = (int) ag_fbf.line_length;

  if (ag_rot == 0) {
    int rw = rx2 - rx1;
    int y;
    for (y = ry1; y < ry2; y++) {
      const color * srow = src + (y * pw) + rx1;
      dword * drow = (dword *) (dst + (y * stride) + (rx1 * agclp));
      if (agclp == 4) {
        ag_neon_swizzle32_row(drow, srow, rw, rps, gps, bps, aps);
      }
      else {
        int x;
        byte * dp = dst + (y * stride) + (rx1 * agclp);
        for (x = 0; x < rw; x++) {
          color c = srow[x];
          dp[x * agclp + rps] = ag_r(c);
          dp[x * agclp + gps] = ag_g(c);
          dp[x * agclp + bps] = ag_b(c);
        }
      }
    }
    return;
  }

  /* Full-screen rotated dirty-rect blit (90 / 180 / 270 deg clockwise)
   * Uses 32x32 cache tiles for 90/270 deg so vertical framebuffer writes stay in L1/L2 cache. */
  int lx, ly;
  if (ag_rot == 90) {
    int ty, tx;
    for (ty = ry1; ty < ry2; ty += 32) {
      int ty_end = (ty + 32 < ry2) ? (ty + 32) : ry2;
      for (tx = rx1; tx < rx2; tx += 32) {
        int tx_end = (tx + 32 < rx2) ? (tx + 32) : rx2;
        for (ly = ty; ly < ty_end; ly++) {
          const color * srow = src + (ly * lw);
          int px = pw - 1 - ly;
          if (px < 0 || px >= pw) continue;
          byte * dcol = dst + (px * agclp);
          for (lx = tx; lx < tx_end; lx++) {
            if (lx < 0 || lx >= ph) continue;
            color c = srow[lx];
            *((dword *) (dcol + (lx * stride))) =
              (((dword) ag_r(c)) << rsh) | (((dword) ag_g(c)) << gsh) | (((dword) ag_b(c)) << bsh) | alpha_mask;
          }
        }
      }
    }
  }
  else if (ag_rot == 180) {
    for (ly = ry1; ly < ry2; ly++) {
      const color * srow = src + (ly * lw);
      int py = ph - 1 - ly;
      if (py < 0 || py >= ph) continue;
      byte * drow = dst + (py * stride);
      for (lx = rx1; lx < rx2; lx++) {
        int px = pw - 1 - lx;
        if (px < 0 || px >= pw) continue;
        color c = srow[lx];
        *((dword *) (drow + (px * agclp))) =
          (((dword) ag_r(c)) << rsh) | (((dword) ag_g(c)) << gsh) | (((dword) ag_b(c)) << bsh) | alpha_mask;
      }
    }
  }
  else { /* 270 deg clockwise */
    int ty, tx;
    for (ty = ry1; ty < ry2; ty += 32) {
      int ty_end = (ty + 32 < ry2) ? (ty + 32) : ry2;
      for (tx = rx1; tx < rx2; tx += 32) {
        int tx_end = (tx + 32 < rx2) ? (tx + 32) : rx2;
        for (ly = ty; ly < ty_end; ly++) {
          const color * srow = src + (ly * lw);
          int px = ly;
          if (px < 0 || px >= pw) continue;
          byte * dcol = dst + (px * agclp);
          for (lx = tx; lx < tx_end; lx++) {
            int py = ph - 1 - lx;
            if (py < 0 || py >= ph) continue;
            color c = srow[lx];
            *((dword *) (dcol + (py * stride))) =
              (((dword) ag_r(c)) << rsh) | (((dword) ag_g(c)) << gsh) | (((dword) ag_b(c)) << bsh) | alpha_mask;
          }
        }
      }
    }
  }
}

static void ag32canvas_to_fb(const color * src) {
  ag32canvas_to_fb_rect(src, 0, 0, agw(), agh());
}

void ag32fbufcopy(dword * bfbz) {
  ag32canvas_to_fb_rect((const color *) bfbz, 0, 0, agw(), agh());
}
void ag16fbufcopy(word * bfbz) {
  int x, y;
  
  for (y = 0; y < ag_fbv.yres; y++) {
    int yp    = y * ag_fbv.xres;
    int ypos  = y * ag_fbf.line_length;
    
    for (x = 0; x < ag_fbv.xres; x++) {
      int xy = yp + x;
      int xp = ypos + (x * agclp);
      // word * fbf = (word *) (((byte *) ag_fbuf) +xp);
      ag_fbuf[xp / 2] = bfbz[xy];
    }
  }
}
void ag_drawcaret() {
  if (ag_caret[2] > 0) {
    if (ag_caret[3] != 0) {
      int i    = 0;
      int crw  = ceil(((float) agdp()) / 2.0);
      
      for (i = 0; i < ag_caret[2]; i++) {
        int ypos = ag_fbf.line_length * (ag_caret[1] + i);
        int j;
        
        for (j = 0; j < crw; j++) {
          int xpos = ypos + ((ag_caret[0] + j) * agclp);
          
          if (xpos >= 0) {
            if (ag_32 == 1) {
              byte * dst = ag_target_fb32();
              if (dst != NULL && xpos < (ag_fbf.smem_len - 4)) {
                dst[xpos + (colorspace_positions[0] >> 3)] = 255 - dst[xpos + (colorspace_positions[0] >> 3)];
                dst[xpos + (colorspace_positions[1] >> 3)] = 255 - dst[xpos + (colorspace_positions[1] >> 3)];
                dst[xpos + (colorspace_positions[2] >> 3)] = 255 - dst[xpos + (colorspace_positions[2] >> 3)];
              }
            }
            else if (xpos < (ag_fbf.smem_len - 2)) {
              int  xp     = xpos / 2;
              color fbc   = ag_16to32(ag_fbuf[xp]);
              byte nr     = 255 - ag_r(fbc);
              byte ng     = 255 - ag_g(fbc);
              byte nb     = 255 - ag_b(fbc);
              ag_fbuf[xp] = ag_rgbto16(ag_rgb(nr, ng, nb));
            }
          }
        }
      }
    }
  }
}

dword ag_rgba32(byte r, byte g, byte b, byte a) {
  return (dword)
         (
           ((r & 0xff) << 16) |
           ((g & 0xff) << 8) |
           (b & 0xff) |
           ((a & 0xff) << 24)
         );
}
dword ag_rgb32(byte r, byte g, byte b) {
  return ag_rgba32(r, g, b, 0xff);
}
byte ag_r32(dword rgb) {
  return (byte) ((rgb >> 16) & 0xff);
}
byte ag_g32(dword rgb) {
  return (byte) ((rgb >> 8) & 0xff);
}
byte ag_b32(dword rgb) {
  return (byte) (rgb & 0xff);
}
byte ag_a32(dword rgb) {
  return (byte) ((rgb >> 24) & 0xff);
}
void ag_setcaret(int x, int y, int h) {
  ag_caret[0] = x;
  ag_caret[1] = y;
  ag_caret[2] = h;
  ag_caret[3] = 1;
}
static void ag_flush_backend(void) {
  if (ag_display_backend == 3) {
    ag_android_flush();
  }
  else if (ag_display_backend == 2) {
    ag_drm_flush();
  }
  else if (ag_fb >= 0) {
    fsync(ag_fb);
    //-- Force Refresh Display
    ag_fbv.yoffset   = 0;
    ag_fbv.activate |= FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
    ioctl(ag_fb, FBIOPUT_VSCREENINFO, &ag_fbv);
  }
}

static void ag_refreshrate_locked(void) {
  //-- Copy Data
  if (ag_32 == 1) {
    if (ag_isbusy == 0) {
      ag32canvas_to_fb(ag_c.data);
      ag_drawcaret();
    }
    else if (ag_isbusy == 2) {
      ag32fbufcopy(ag_bz32);
      ag_busyprogress();
    }
    else if (ag_lastbusy < alib_tick() - 26) {
      ag_copybusy("Please Wait...");
      ag_isbusy = 2;
    }
  }
  else {
    if (ag_isbusy == 0) {
      if (ag_16strd == 0) {
        memcpy(ag_fbuf, ag_b, ag_fbsz);
      }
      else {
        ag16fbufcopy(ag_b);
      }
      
      ag_drawcaret();
    }
    else if (ag_isbusy == 2) {
      if (ag_16strd == 0) {
        memcpy(ag_fbuf, ag_bz, ag_fbsz);
      }
      else {
        ag16fbufcopy(ag_bz);
      }
      
      ag_busyprogress();
    }
    else if (ag_lastbusy < alib_tick() - 26) {
      ag_copybusy("Please Wait...");
      ag_isbusy = 2;
    }
  }
  
  //-- Wait For Draw / Flush Display
  ag_flush_backend();
}

void ag_refreshrate() {
  pthread_mutex_lock(&ag_sync_mutex);
  ag_refreshrate_locked();
  pthread_mutex_unlock(&ag_sync_mutex);
}

byte ag_sync_locked = 0;
//-- Sync Display (Dirty-Rect Coherent + NEON SIMD + Mutex-Safe Rotation)
void ag_sync() {
  //-- Always On Footer
  ag_isbusy = 0;
  
  if (!ag_sync_locked) {
    pthread_mutex_lock(&ag_sync_mutex);
    ag_refreshlock = 1;
    
    if (ag_32 == 1) {
      int lw = agw();
      int lh = agh();
      int force_full = (ag_force_full_frames > 0);
      if (force_full) {
        ag_force_full_frames--;
      }
      int cx1 = (!force_full && ag_c.dirty) ? ag_c.dirty_x1 : 0;
      int cy1 = (!force_full && ag_c.dirty) ? ag_c.dirty_y1 : 0;
      int cx2 = (!force_full && ag_c.dirty) ? ag_c.dirty_x2 : lw;
      int cy2 = (!force_full && ag_c.dirty) ? ag_c.dirty_y2 : lh;
      if (cx1 < 0) cx1 = 0;
      if (cy1 < 0) cy1 = 0;
      if (cx2 > lw) cx2 = lw;
      if (cy2 > lh) cy2 = lh;

      /* Union with previous frame's dirty rect so double-buffered DRM/Android
       * backbuffers never retain stale pixels across buffer swaps.
       */
      int bx1 = cx1, by1 = cy1, bx2 = cx2, by2 = cy2;
      if (!force_full && ag_prev_dirty) {
        if (ag_prev_dx1 < bx1) bx1 = ag_prev_dx1;
        if (ag_prev_dy1 < by1) by1 = ag_prev_dy1;
        if (ag_prev_dx2 > bx2) bx2 = ag_prev_dx2;
        if (ag_prev_dy2 > by2) by2 = ag_prev_dy2;
      }
      if (bx1 < 0) bx1 = 0;
      if (by1 < 0) by1 = 0;
      if (bx2 > lw) bx2 = lw;
      if (by2 > lh) by2 = lh;
      if (ag_caret[2] > 0) {
        int crw = (int) ceil(((float) agdp()) / 2.0f) + 2;
        if (ag_caret[0] < bx1) bx1 = ag_caret[0];
        if (ag_caret[1] < by1) by1 = ag_caret[1];
        if (ag_caret[0] + crw > bx2) bx2 = ag_caret[0] + crw;
        if (ag_caret[1] + ag_caret[2] > by2) by2 = ag_caret[1] + ag_caret[2];
      }

      ag32canvas_to_fb_rect(ag_c.data, bx1, by1, bx2, by2);
      ag_drawcaret();
      ag_flush_backend();

      /* Update ag_prev32 only for the newly-dirtied region */
      if (ag_prev32 != NULL && ag_c.data != NULL) {
        int ux1 = cx1, uy1 = cy1, ux2 = cx2, uy2 = cy2;
        if (ux1 == 0 && uy1 == 0 && ux2 == lw && uy2 == lh) {
          memcpy(ag_prev32, ag_c.data, (size_t) ag_c.sz);
        }
        else if (ux1 < ux2 && uy1 < uy2) {
          size_t row_bytes = (size_t)(ux2 - ux1) * sizeof(color);
          int ry;
          for (ry = uy1; ry < uy2; ry++) {
            size_t off = (size_t) ry * (size_t) lw + (size_t) ux1;
            memcpy(ag_prev32 + off, ag_c.data + off, row_bytes);
          }
        }
      }

      ag_prev_dx1   = cx1;
      ag_prev_dy1   = cy1;
      ag_prev_dx2   = cx2;
      ag_prev_dy2   = cy2;
      ag_prev_dirty = force_full ? 0 : 1;
      ag_clear_dirty(&ag_c);
    }
    else {
      int total16 = agw() * agh();
      ag_neon_argb32_to_rgb565(ag_b, ag_c.data, total16);
      if (ag_prev32 != NULL) {
        memcpy(ag_prev32, ag_c.data, (size_t) ag_c.sz);
      }
      ag_clear_dirty(&ag_c);
      ag_refreshrate_locked();
    }
    
    ag_refreshlock = 0;
    pthread_mutex_unlock(&ag_sync_mutex);
  }
}
void ag_sync_force() {
  if (ag_sync_locked) {
    ag_sync_locked = 0;
  }
  else {
    ag_mark_dirty_all(&ag_c);
    ag_sync();
  }
}
static void * ag_sync_fade_thread(void * cookie) {
  int frame = (int)(intptr_t) cookie;
  ag_isbusy = 0;
  ag_sync_locked = 1;
  ag_refreshlock = 1;
  
  if (frame > 0 && ag_prev32 != NULL && ag_c.data != NULL) {
    int total = agw() * agh();
    color * blendbuf = (color *) malloc((size_t) total * sizeof(color));
    if (blendbuf != NULL) {
      long long t0 = ag_now_us();
      const long long dur_us = 160000LL;
      while (ag_sync_locked) {
        long long elapsed = ag_now_us() - t0;
        if (elapsed >= dur_us) {
          break;
        }
        float u = (float) elapsed / (float) dur_us;
        float inv = 1.0f - u;
        float ease = 1.0f - (inv * inv * inv);
        byte perc = (byte) (ease * 255.0f);
        if (perc == 0) perc = 1;
        if (perc >= 254) break;
        ag_neon_blend_buf_row(blendbuf, ag_prev32, ag_c.data, perc, total);
        if (ag_32 == 1) {
          ag32canvas_to_fb(blendbuf);
          ag_flush_backend();
        }
        else {
          ag_neon_argb32_to_rgb565(ag_b, blendbuf, total);
          ag_refreshrate();
        }
        if (ag_display_backend != 2 && ag_display_backend != 3) {
          usleep(8000);
        }
      }
      free(blendbuf);
    }
  }
  
  ag_refreshlock = 0;
  ag_sync_locked = 0;
  ag_mark_dirty_all(&ag_c);
  ag_prev_dirty = 0;
  ag_sync();
  return NULL;
}
void ag_sync_fade_wait(int frame) {
  ag_sync_fade_thread((void *)(intptr_t) frame);
}
void ag_sync_fade(int frame) {
  pthread_t threadsyncfade;
  pthread_create(&threadsyncfade, NULL, ag_sync_fade_thread, (void *)(intptr_t) frame);
  pthread_detach(threadsyncfade);
}
byte ag_blur_h(CANVAS * d, CANVAS * s, int radius) {
  if (radius < 1) {
    return 0;
  }
  
  if (s == NULL) {
    return 0;
  }
  
  if (d == NULL) {
    d = &ag_c;
  }
  
  int x, y, k;
  int rad = radius * 2;
  int radd = rad + 1;
  
  for (y = 0; y < s->h; y++) {
    dword r = 0;
    dword g = 0;
    dword b = 0;
    
    for (k = 0; (k <= radius) && (k < s->w); k++) {
      color * cl = agxy(s, k, y);
      
      if (cl != NULL) {
        r += ag_r(cl[0]);
        g += ag_g(cl[0]);
        b += ag_b(cl[0]);
      }
    }
    
    //-- Dither Engine
    float vr = r / radd;
    float vg = g / radd;
    float vb = b / radd;
    byte  nr = ag_close_r(round(vr));
    byte  ng = ag_close_g(round(vg));
    byte  nb = ag_close_b(round(vb));
    float er = vr - nr;
    float eg = vg - ng;
    float eb = vb - nb;
    //-- Save
    ag_setpixel(d, 0, y, ag_rgb(nr, ng, nb));
    
    for (x = 1; x < s->w; x++) {
      if (x > radius) {
        color * cl = agxy(s, x - radius - 1, y);
        r -= ag_r(cl[0]);
        g -= ag_g(cl[0]);
        b -= ag_b(cl[0]);
      }
      
      if (x < s->w - (radius + 1)) {
        color * cl = agxy(s, x + radius, y);
        r += ag_r(cl[0]);
        g += ag_g(cl[0]);
        b += ag_b(cl[0]);
      }
      
      //-- Dither Engine
      vr = min((r / radd) + er, 255);
      vg = min((g / radd) + eg, 255);
      vb = min((b / radd) + eb, 255);
      nr = ag_close_r(round(vr));
      ng = ag_close_g(round(vg));
      nb = ag_close_b(round(vb));
      er = vr - nr;
      eg = vg - ng;
      eb = vb - nb;
      //-- Save
      ag_setpixel(d, x, y, ag_rgb(nr, ng, nb));
    }
  }
  
  return 1;
}
byte ag_blur_v(CANVAS * d, CANVAS * s, int radius) {
  if (radius < 1) {
    return 0;
  }
  
  if (s == NULL) {
    return 0;
  }
  
  if (d == NULL) {
    d = &ag_c;
  }
  
  int x, y, k;
  int rad = radius * 2;
  int radd = rad + 1;
  
  for (x = 0; x < s->w; x++) {
    dword r = 0;
    dword g = 0;
    dword b = 0;
    
    for (k = 0; (k <= radius) && (k < s->h); k++) {
      color * cl = agxy(s, x, k);
      
      if (cl != NULL) {
        r += ag_r(cl[0]);
        g += ag_g(cl[0]);
        b += ag_b(cl[0]);
      }
    }
    
    //-- Dither Engine
    float vr = r / radd;
    float vg = g / radd;
    float vb = b / radd;
    byte  nr = ag_close_r(round(vr));
    byte  ng = ag_close_g(round(vg));
    byte  nb = ag_close_b(round(vb));
    float er = vr - nr;
    float eg = vg - ng;
    float eb = vb - nb;
    //-- Save
    ag_setpixel(d, x, 0, ag_rgb(nr, ng, nb));
    
    for (y = 1; y < s->h; y++) {
      if (y > radius) {
        color * cl = agxy(s, x, y - radius - 1);
        r -= ag_r(cl[0]);
        g -= ag_g(cl[0]);
        b -= ag_b(cl[0]);
      }
      
      if (y < s->h - (radius + 1)) {
        color * cl = agxy(s, x, y + radius);
        r += ag_r(cl[0]);
        g += ag_g(cl[0]);
        b += ag_b(cl[0]);
      }
      
      //-- Dither Engine
      vr = min((r / radd) + er, 255);
      vg = min((g / radd) + eg, 255);
      vb = min((b / radd) + eb, 255);
      nr = ag_close_r(round(vr));
      ng = ag_close_g(round(vg));
      nb = ag_close_b(round(vb));
      er = vr - nr;
      eg = vg - ng;
      eb = vb - nb;
      //--Save
      ag_setpixel(d, x, y, ag_rgb(nr, ng, nb));
    }
  }
  
  return 1;
}
byte ag_blur(CANVAS * d, CANVAS * s, int radius) {
  if (radius < 1) {
    return 0;
  }
  
  CANVAS tmp;
  ag_canvas(&tmp, s->w, s->h);
  ag_blur_h(&tmp, s, radius);
  ag_blur_v(d, &tmp, radius);
  ag_ccanvas(&tmp);
  return 1;
}
//-- CREATE CANVAS (Native 32-bit ARGB8888)
void ag_canvas(CANVAS * c, int w, int h) {
  c->w        = w;
  c->h        = h;
  c->sz       = (w * h * (int) sizeof(color));
  c->data     = (color *) malloc((size_t) c->sz);
  c->dirty_x1 = 0;
  c->dirty_y1 = 0;
  c->dirty_x2 = w;
  c->dirty_y2 = h;
  c->dirty    = 1;
  if (c->data != NULL) {
    ag_neon_fill32(c->data, AG_COLOR_BLACK, w * h);
  }
}

//-- RELEASE CANVAS
void ag_ccanvas(CANVAS * c) {
  if (c->data) {
    free(c->data);
  }
  
  c->data  = NULL;
  c->dirty = 0;
}

//-- Get Main Canvas
CANVAS * agc() {
  return &ag_c;
}

//-- Clear Canvas
void ag_blank(CANVAS * c) {
  if (c == NULL) {
    c = &ag_c;
  }
  if (c->data != NULL) {
    ag_neon_fill32(c->data, AG_COLOR_BLACK, c->w * c->h);
  }
  ag_mark_dirty_all(c);
}

//-- Physical Panel Dimensions
int ag_phys_w() {
  return (int) ag_fbv.xres;
}
int ag_phys_h() {
  return (int) ag_fbv.yres;
}

//-- Full-Screen Rotation (0, 90, 180, 270 deg clockwise)
int ag_get_rotation(void) {
  return ag_rot;
}
void ag_set_rotation(int deg) {
  deg = ((deg % 360) + 360) % 360;
  if (deg != 0 && deg != 90 && deg != 180 && deg != 270) deg = 0;
  if (deg == ag_rot) return;

  ag_sync_locked = 0;
  pthread_mutex_lock(&ag_sync_mutex);
  ag_refreshlock = 1;
  ag_isbusy = 0;
  ag_caret[2] = 0;
  ag_rot = deg;
  if (ag_display_backend != 0 && ag_c.data != NULL) {
    ag_c.w = agw();
    ag_c.h = agh();
    ag_neon_fill32(ag_c.data, AG_COLOR_BLACK, ag_c.w * ag_c.h);
    ag_mark_dirty_all(&ag_c);
    ag_prev_dirty = 0;
    ag_force_full_frames = 2;
    if (ag_prev32 != NULL) {
      ag_neon_fill32(ag_prev32, AG_COLOR_BLACK, ag_c.w * ag_c.h);
    }
    if (ag_32 == 1) {
      byte * fb = ag_target_fb32();
      if (fb != NULL && ag_fbsz > 0) {
        memset(fb, 0, (size_t) ag_fbsz);
      }
    }
  }
  ag_refreshlock = 0;
  pthread_mutex_unlock(&ag_sync_mutex);
}

//-- Logical Width (rotation-aware)
int agw() {
  return (ag_rot == 90 || ag_rot == 270) ? (int) ag_fbv.yres : (int) ag_fbv.xres;
}

//-- Logical Height (rotation-aware)
int agh() {
  return (ag_rot == 90 || ag_rot == 270) ? (int) ag_fbv.xres : (int) ag_fbv.yres;
}

int agdp() {
  return ag_dp;
}
void set_agdp(int dp) {
  if (dp < 1) dp = 1;
  ag_base_dp = dp;
  ag_dp = (ag_ui_scale_pct == 100) ? dp : ag_compute_scaled_dp(ag_base_dp, ag_ui_scale_pct);
}

//-- Convert String to Color
color strtocolor(char * c) {
  if (c[0] != '#') {
    return 0;
  }
  
  char out[9] = {'0', 'x'};
  int  i;
  
  if (strlen(c) == 7) {
    for (i = 1; i < 7; i++) {
      out[i + 1] = c[i];
    }
  }
  else if (strlen(c) == 4) {
    for (i = 0; i < 3; i++) {
      out[(i * 2) + 2] = c[i + 1];
      out[(i * 2) + 3] = c[i + 1];
    }
  }
  else {
    return 0;
  }
  
  out[8] = 0;
  dword ul = strtoul(out, NULL, 0);
  return ag_rgb(ag_r32(ul), ag_g32(ul), ag_b32(ul));
}

//-- Draw Canvas To Canvas Extra
byte ag_draw_ex(CANVAS * dc, CANVAS * sc, int dx, int dy, int sx, int sy, int sw, int sh) {
  if (sc == NULL) {
    return 0;
  }
  
  if (dc == NULL) {
    dc = &ag_c;
  }
  
  if (dx >= dc->w) {
    return 0;
  }
  
  if (dy >= dc->h) {
    return 0;
  }
  
  if (sx < 0) {
    dx += abs(sx);
    sw -= abs(sx);
    sx = 0;
  }
  
  if (sy < 0) {
    dy += abs(sy);
    sh -= abs(sy);
    sy = 0;
  }
  
  if (sw + sx >= sc->w) {
    sw -= (sw + sx) - sc->w;
  }
  
  if (sh + sy >= sc->h) {
    sh -= (sh + sy) - sc->h;
  }
  
  if ((sw <= 0) || (sh <= 0)) {
    return 0;
  }
  
  int sr_w = sw;
  int sr_h = sh;
  int sr_x = sx;
  int sr_y = sy;
  int ds_x = dx;
  int ds_y = dy;
  
  if (dx < 0) {
    int ndx = abs(dx);
    sr_x += ndx;
    sr_w -= ndx;
    ds_x = 0;
  }
  
  if (dy < 0) {
    int ndy = abs(dy);
    sr_y += ndy;
    sr_h -= ndy;
    ds_y = 0;
  }
  
  if (sr_w + ds_x > dc->w) {
    sr_w = dc->w - ds_x;
  }
  
  if (sr_h + ds_y > dc->h) {
    sr_h = dc->h - ds_y;
  }

  if (sr_w <= 0 || sr_h <= 0 || sr_x >= sc->w || sr_y >= sc->h) {
    return 0;
  }
  
  int y;
  int bpp      = (int) sizeof(color);
  int pos_sr_x = sr_x * bpp;
  int pos_ds_x = ds_x * bpp;
  int pos_sc_w = sc->w * bpp;
  int pos_dc_w = dc->w * bpp;
  int copy_sz  = sr_w * bpp;
  byte * src   = ((byte *) sc->data);
  byte * dst   = ((byte *) dc->data);
  
  for (y = 0; y < sr_h; y++) {
    memcpy(
      dst + ((ds_y + y) * pos_dc_w) + pos_ds_x,
      src + ((sr_y + y) * pos_sc_w) + pos_sr_x,
      copy_sz
    );
  }
  ag_mark_dirty(dc, ds_x, ds_y, sr_w, sr_h);
  return 1;
}

//-- Draw Canvas To Canvas
byte ag_draw(CANVAS * dc, CANVAS * sc, int dx, int dy) {
  if (sc == NULL) {
    return 0;
  }
  
  return ag_draw_ex(dc, sc, dx, dy, 0, 0, sc->w, sc->h);
}

//-- Pixel
color * agxy(CANVAS * _b, int x, int y) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  if ((x < 0) || (y < 0)) {
    return NULL;
  }
  
  if ((x >= _b->w) || (y >= _b->h)) {
    return NULL;
  }
  
  return _b->data + ((y * _b->w) + x);
}

//-- SetPixel
byte ag_setpixel(CANVAS * _b, int x, int y, color cl) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  color * c = agxy(_b, x, y);
  
  if (c == NULL) {
    return 0;
  }
  
  c[0] = cl | 0xFF000000U;
  ag_mark_dirty(_b, x, y, 1, 1);
  return 1;
}

byte ag_spixel(CANVAS * _b, float x, float y, color cl) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  int fx = floor(x);
  int fy = floor(y);
  float ax = x - fx;
  float ay = y - fy;
  float sz = ax + ay;
  
  if (sz == 0) {
    return ag_setpixel(_b, fx, fy, cl);
  }
  
  ag_subpixel(_b, fx    , fy,   cl,  (byte) ((((1 - ax) + (1 - ay))  * 255) / 4));
  ag_subpixel(_b, fx + 1  , fy,   cl,  (byte) (((ax + (1 - ay))      * 255) / 4));
  ag_subpixel(_b, fx    , fy + 1, cl,  (byte) ((((1 - ax) + ay)      * 255) / 4));
  ag_subpixel(_b, fx + 1  , fy + 1, cl,  (byte) (((ax + ay)          * 255) / 4));
  return 1;
}

//-- SubPixel
byte ag_subpixel(CANVAS * _b, int x, int y, color cl, byte l) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  if (l >= 255) {
    return ag_setpixel(_b, x, y, cl);
  }
  
  if (l <= 0) {
    return 1;
  }
  
  color * c = agxy(_b, x, y);
  
  if (c == NULL) {
    return 0;
  }
  
  c[0] = ag_calculatealpha(c[0], cl, l);
  ag_mark_dirty(_b, x, y, 1, 1);
  return 1;
}

//-- SubPixelGet
color ag_subpixelget(CANVAS * _b, int x, int y, color cl, byte l) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  if (l >= 255) {
    return cl;
  }
  
  color * c = agxy(_b, x, y);
  
  if (c == NULL) {
    return 0;
  }
  
  return ag_calculatealpha(c[0], cl, l);
}
//-- SubPixelGet32
dword ag_subpixelget32(CANVAS * _b, int x, int y, dword cl, byte l) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  if (l >= 255) {
    return cl;
  }
  
  color * c = agxy(_b, x, y);
  
  if (c == NULL) {
    return 0;
  }
  
  return ag_calculatealpha16to32(c[0], cl, l);
}
//-- Draw Rectangle (NEON SIMD Fill + Dirty-Rect)
byte ag_rect(CANVAS * _b, int x, int y, int w, int h, color cl) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  int x2 = x + w;
  if (x2 > _b->w) x2 = _b->w;
  int y2 = y + h;
  if (y2 > _b->h) y2 = _b->h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  
  w = x2 - x;
  h = y2 - y;
  if (w <= 0 || h <= 0) {
    return 1;
  }
  color fill = cl | 0xFF000000U;
  int yy;
  for (yy = y; yy < y2; yy++) {
    ag_neon_fill32(_b->data + (yy * _b->w) + x, fill, w);
  }
  ag_mark_dirty(_b, x, y, w, h);
  return 1;
}
//-- Draw Translucent Rectangle (NEON SIMD Blend + Dirty-Rect)
byte ag_rectopa(CANVAS * _b, int x, int y, int w, int h, color cl, byte l) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  int x2 = x + w;
  if (x2 > _b->w) x2 = _b->w;
  int y2 = y + h;
  if (y2 > _b->h) y2 = _b->h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  
  w = x2 - x;
  h = y2 - y;
  if (w <= 0 || h <= 0 || l == 0) {
    return 1;
  }
  int yy;
  for (yy = y; yy < y2; yy++) {
    ag_neon_blend_const_row(_b->data + (yy * _b->w) + x, cl | 0xFF000000U, l, w);
  }
  ag_mark_dirty(_b, x, y, w, h);
  return 1;
}
//-- Draw Rounded Gradient Rectangle
void ag_dither(byte * qe, int qp, int qx, int dthx, int dthy, int dthw, int dthh, byte r, byte g, byte b) {
  byte errb[3] = {r, g, b};
  int dtht = dthx + dthy;
  int dthr = (dtht  ) % 3;
  int dthg = (dtht + 1) % 3;
  int dthb = (dtht + 2) % 3;
  
  if (dthx < dthw - 1) {
    qe[qx + 3 + dthr] += errb[dthr];
  }
  
  if (dthy < dthh - 1) {
    qx = ((qp * dthw) + dthx) * 3;
    qe[qx + dthg] += errb[dthg];
    
    if (dthx > 0) {
      qe[qx - 3 + dthb] += errb[dthb];
    }
  }
}


#define ag_rndsave(a,b,c) a=min( a+((byte) (((b+c)  * 255) / 4)) , 255)
byte ag_roundgrad(CANVAS * _b, int x, int y, int w, int h, color cl1, color cl2, int roundsz) {
  return ag_roundgrad_ex(_b, x, y, w, h, cl1, cl2, roundsz, 1, 1, 1, 1);
}
byte ag_roundgrad_ex(CANVAS * _b, int x, int y, int w, int h, color cl1, color cl2, int roundsz, byte tlr, byte trr, byte blr, byte brr) {
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  if ((tlr == 2) || (trr == 2) || (blr == 2) || (brr == 2)) {
    if (tlr == 2) {
      tlr = 1;
    }
    
    if (trr == 2) {
      trr = 1;
    }
    
    if (blr == 2) {
      blr = 1;
    }
    
    if (brr == 2) {
      brr = 1;
    }
  }
  else {
    if (roundsz > h / 2) {
      roundsz = h / 2;
    }
    
    if (roundsz > w / 2) {
      roundsz = w / 2;
    }
  }
  
  if (roundsz < 0) {
    roundsz = 0;
  }
  
  //-- ANTIALIAS ROUNDED
  int rndsz;
  byte * rndata;
  
  if (roundsz > 0) {
    rndsz  = roundsz * roundsz;
    rndata = malloc(rndsz);
    memset(rndata, 0, rndsz);
    float inc = 180;
    float incz = 40 / roundsz;
    
    if (roundsz > 40) {
      incz = 1;
    }
    
    while (inc <= 270) {
      float rd  = (inc * M_PI / 180);
      float xp  = roundsz + (sin(rd) * roundsz); // X Axis
      float yp  = roundsz + (cos(rd) * roundsz); // Y Axis
      int fx    = floor(xp);
      int fy    = floor(yp);
      float ax  = xp - fx;
      float ay  = yp - fy;
      float sz  = ax + ay;
      
      if ((fx >= 0) && (fy >= 0) && (fx < roundsz) && (fy < roundsz)) {
        ag_rndsave(rndata[fx + fy * roundsz], 1 - ax, 1 - ay);
        
        if (fx < roundsz - 1) {
          ag_rndsave(rndata[fx + 1 + fy * roundsz], ax, 1 - ay);
        }
        
        if (fy < roundsz - 1) {
          ag_rndsave(rndata[fx + (1 + fy)*roundsz], 1 - ax, ay);
        }
        
        if ((fx < roundsz - 1) && (fy < roundsz - 1)) {
          ag_rndsave(rndata[(fx + 1) + (1 + fy)*roundsz], ax, ay);
        }
      }
      
      inc += incz;
    }
    
    int rndx, rndy;
    
    for (rndy = 0; rndy < roundsz; rndy++) {
      byte alpy = 0;
      byte alpf = 0;
      
      for (rndx = 0; rndx < roundsz; rndx++) {
        byte alpx = rndata[rndx + rndy * roundsz];
        
        if ((alpy < alpx) && (!alpf)) {
          alpy = alpx;
        }
        else if (alpf || (alpy > alpx)) {
          alpf = 1;
          rndata[rndx + rndy * roundsz] = 255;
        }
      }
    }
  }
  
  //-- FIXING
  int x2 = x + w;
  int y2 = y + h;
  int xx, yy;
  int cx1 = (x < 0) ? 0 : x;
  int cx2 = (x2 > _b->w) ? _b->w : x2;
  int cy1 = (y < 0) ? 0 : y;
  int cy2 = (y2 > _b->h) ? _b->h : y2;

  //-- LOOPS (Native 32-bit ARGB8888 + NEON interior row fill, zero error-diffusion overhead)
  for (yy = cy1; yy < cy2; yy++) {
    int absy = yy - y;
    byte falpha = (h > 0) ? (byte) min((((float) 255 / h) * absy), 255) : 0;
    color linecolor = (cl1 == cl2) ? (cl1 | 0xFF000000U) : ag_calculatealpha(cl1, cl2, falpha);

    byte in_top = (roundsz > 0 && absy < roundsz);
    byte in_bot = (roundsz > 0 && yy >= y2 - roundsz);
    int left_end  = (in_top && tlr) || (in_bot && blr) ? min(x + roundsz, cx2) : cx1;
    int right_beg = (in_top && trr) || (in_bot && brr) ? max(x2 - roundsz, left_end) : cx2;
    if (left_end < cx1) left_end = cx1;
    if (right_beg > cx2) right_beg = cx2;

    color * row = _b->data + (yy * _b->w);

    /* Left rounded corner AA pixels */
    for (xx = cx1; xx < left_end; xx++) {
      int absx = xx - x;
      int abyy = in_top ? absy : (roundsz - ((yy + roundsz) - y2) - 1);
      byte a = rndata[abyy * roundsz + absx];
      if (a == 255) row[xx] = linecolor;
      else if (a > 0) row[xx] = ag_calculatealpha(row[xx], linecolor, a);
    }

    /* Fast NEON solid span across the flat interior */
    if (right_beg > left_end) {
      ag_neon_fill32(row + left_end, linecolor, right_beg - left_end);
    }

    /* Right rounded corner AA pixels */
    for (xx = right_beg; xx < cx2; xx++) {
      int absx = roundsz - ((xx + roundsz) - x2) - 1;
      int abyy = in_top ? absy : (roundsz - ((yy + roundsz) - y2) - 1);
      byte a = rndata[abyy * roundsz + absx];
      if (a == 255) row[xx] = linecolor;
      else if (a > 0) row[xx] = ag_calculatealpha(row[xx], linecolor, a);
    }
  }
  
  if (roundsz > 0) {
    free(rndata);
  }
  ag_mark_dirty(_b, cx1, cy1, cx2 - cx1, cy2 - cy1);
  return 1;
}

/******************************[ FONT FUNCTIONS ]******************************/
//-- Load Small Font
/* DRAW LIST BULLET */
byte ag_fontready(byte isbig) {
  if (ag_font_onload) {
    return 0;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  
  if (isfreetype) {
    return aft_fontready(isbig);
  }
  
  PNGFONTS * fnt = isbig ? &AG_BIG_FONT : &AG_SMALL_FONT;
  return fnt->loaded;
}
int ag_bulletwidth(byte isbig) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  float h = (float) ag_fontheight(isbig);
  int s = ceil(((float)h) / 2.5);
  
  if (s % 2 != 0) {
    s--;
  }
  
  if (s == 0) {
    s = 2;
  }
  
  return s;
}
void ag_draw_bullet(CANVAS * _b, int x, int y, color cl, byte isbig, byte type) {
  if (!ag_fontready(isbig)) {
    return;
  }
  
  int h = ag_fontheight(isbig);
  int w = ag_bulletwidth(isbig);
  int s = min(h, w);
  int vx = ceil(((float) (w - s)) / 2);
  int vy = ceil(((float) (h - s)) / 2);
  ag_roundgrad(_b, vx + x, vy + y, s, s, cl, cl, (type % 2 == 0) ? 0 : s);
}
byte ag_loadsmallfont(char * fontname, byte is_freetype, char * relativeto) {
  while (ag_oncopybusy) {
    usleep(50);
  }
  
  ag_font_onload = 1;
  byte r = 0;
  
  if ((is_freetype != 0) && (relativeto != NULL)) {
    AG_SMALL_FONT_FT = 0;
    r = aft_load(fontname, is_freetype + 1, 0, relativeto);
    
    if (r) {
      AG_SMALL_FONT_FT = 1;
    }
  }
  else {
    apng_closefont(&AG_SMALL_FONT);
    r = apng_loadfont(&AG_SMALL_FONT, fontname);
    
    if (r) {
      AG_SMALL_FONT_FT = 0;
    }
  }
  
  ag_font_onload = 0;
  return r;
}
//-- Load Big Font
byte ag_loadbigfont(char * fontname, byte is_freetype, char * relativeto) {
  while (ag_oncopybusy) {
    usleep(50);
  }
  
  ag_font_onload = 1;
  byte r = 0;
  
  if ((is_freetype != 0) && (relativeto != NULL)) {
    AG_BIG_FONT_FT = 0;
    r = aft_load(fontname, is_freetype + 1, 1, relativeto);
    
    if (r) {
      AG_BIG_FONT_FT = 1;
    }
  }
  else {
    apng_closefont(&AG_BIG_FONT);
    r = apng_loadfont(&AG_BIG_FONT, fontname);
    
    if (r) {
      AG_BIG_FONT_FT = 0;
    }
  }
  
  ag_font_onload = 0;
  return r;
}
//-- Load Big Font
byte ag_loadfixedfont(char * fontname, byte is_freetype, char * relativeto) {
  while (ag_oncopybusy) {
    usleep(50);
  }
  
  ag_font_onload = 1;
  byte r = 0;
  
  if (relativeto != NULL) {
    r = aft_load(fontname, is_freetype + 1, 2, relativeto);
  }
  
  ag_font_onload = 0;
  return r;
}
void ag_closefonts() {
  apng_closefont(&AG_BIG_FONT);
  apng_closefont(&AG_SMALL_FONT);
}

//-- Draw Character
byte ag_drawchar_ex(CANVAS * _b, int x, int y, int c, color cl, byte isbig, byte underline, byte bold, byte italic) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  
  if (isfreetype) {
    return aft_drawfont(_b, isbig, c, x, y, cl, underline, bold, italic, 1);
  }
  
  int yy, xx;
  y++;
  int cd = ((int) c) - 32;
  
  if (cd < 0) {
    return 0;
  }
  
  if (cd == 137) {
    cd = 95;
  }
  
  if (cd > 95) {
    return 0;
  }
  
  PNGFONTS * fnt = isbig ? &AG_BIG_FONT : &AG_SMALL_FONT;
  return apng_drawfont(_b, fnt, cd, x, y, cl, underline, bold);
}
byte ag_drawchar(CANVAS * _b, int x, int y, int c, color cl, byte isbig) {
  return ag_drawchar_ex(_b, x, y, c, cl, isbig, 0, 0, 0);
}
//-- Calculate Font Width
byte ag_fontwidth(int c, byte isbig) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  
  if (isfreetype) {
    return aft_fontwidth(c, isbig);
  }
  
  PNGFONTS * fnt = isbig ? &AG_BIG_FONT : &AG_SMALL_FONT;
  int cd = ((int) c) - 32;
  
  if (cd < 0) {
    return 0;
  }
  
  if (cd == 137) {
    cd = 95;
  }
  
  if (cd > 95) {
    return 0;
  }
  
  return fnt->fw[cd];
}
int ag_fontwidth_kerning(int c, int p, byte isbig) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  
  if (isfreetype) {
    return aft_fontwidth(c, isbig) + aft_kern(c, p, isbig);
  }
  
  return ag_fontwidth(c, isbig);
}
byte ag_isfreetype(byte isbig) {
  return (isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT);
}
int ag_tabwidth(int x, byte isbig) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  
  if (isfreetype) {
    int spacesz = aft_spacewidth(isbig) * 8;
    return (spacesz - (x % spacesz));
  }
  
  PNGFONTS * fnt = isbig ? &AG_BIG_FONT : &AG_SMALL_FONT;
  
  if (!fnt->loaded) {
    return 0;
  }
  
  int spacesz = fnt->fw[0] * 8;
  return (spacesz - (x % spacesz));
}

//-- Colorset
static char ag_colorsets[28][14] = {
  "#winbg",
  "#winbg_g",
  "#winfg",
  "#winfg_gray",
  "#dialogbg",
  "#dialogbg_g",
  "#dialogfg",
  "#textbg",
  "#textfg",
  "#textfg_gray",
  "#controlbg",
  "#controlbg_g",
  "#controlfg",
  "#selectbg",
  "#selectbg_g",
  "#selectfg",
  "#titlebg",
  "#titlebg_g",
  "#titlefg",
  "#dlgtitlebg",
  "#dlgtitlebg_g",
  "#dlgtitlefg",
  "#scrollbar",
  "#navbg",
  "#navbg_g",
  "#border",
  "#border_g",
  "#progressglow"
};
//-- get Color By Index
color ag_getcolorset(int color_index) {
  color cl = 0;
  
  switch (color_index) {
    case 0:
      cl = acfg()->winbg;
      break;
      
    case 1:
      cl = acfg()->winbg_g;
      break;
      
    case 2:
      cl = acfg()->winfg;
      break;
      
    case 3:
      cl = acfg()->winfg_gray;
      if (cl == acfg()->winbg) {
        cl = ag_rgb(180, 180, 180);
      }
      break;
      
    case 4:
      cl = acfg()->dialogbg;
      break;
      
    case 5:
      cl = acfg()->dialogbg_g;
      break;
      
    case 6:
      cl = acfg()->dialogfg;
      break;
      
    case 7:
      cl = acfg()->textbg;
      break;
      
    case 8:
      cl = acfg()->textfg;
      break;
      
    case 9:
      cl = acfg()->textfg_gray;
      break;
      
    case 10:
      cl = acfg()->controlbg;
      break;
      
    case 11:
      cl = acfg()->controlbg_g;
      break;
      
    case 12:
      cl = acfg()->controlfg;
      break;
      
    case 13:
      cl = acfg()->selectbg;
      break;
      
    case 14:
      cl = acfg()->selectbg_g;
      if (cl == acfg()->dialogbg && cl == acfg()->winbg) {
        cl = ag_rgb(204, 204, 204);
      }
      break;
      
    case 15:
      cl = acfg()->selectfg;
      break;
      
    case 16:
      cl = acfg()->titlebg;
      break;
      
    case 17:
      cl = acfg()->titlebg_g;
      break;
      
    case 18:
      cl = acfg()->titlefg;
      break;
      
    case 19:
      cl = acfg()->dlgtitlebg;
      break;
      
    case 20:
      cl = acfg()->dlgtitlebg_g;
      break;
      
    case 21:
      cl = acfg()->dlgtitlefg;
      break;
      
    case 22:
      cl = acfg()->scrollbar;
      break;
      
    case 23:
      cl = acfg()->navbg;
      break;
      
    case 24:
      cl = acfg()->navbg_g;
      break;
      
    case 25:
      cl = acfg()->border;
      break;
      
    case 26:
      cl = acfg()->border_g;
      break;
      
    case 27:
      cl = acfg()->progressglow;
      break;
  };
  
  return cl;
}
byte ag_check_escape(int * soff, const char ** ssource, char * buf, byte realescape, byte * o) {
  if (*soff > 255) {
    return 0;
  }
  
  const char * s = *ssource;
  char off = (char) * soff;
  int  i = 0;
  char tb[15];
  
  if ((off == '\\') && (*s == '<')) {
    *soff = *s++;
    *ssource = s;
    
    if (o != NULL) {
      *o = 1;
    }
  }
  else if ((off == '<') && ((*s == 'u') || (*s == 'i') || (*s == 'b') || (*s == 'q') || (*s == '*') || (*s == '@') || (*s == '#') || (*s == '/'))) {
    const char * sv = s;
    memset(tb, 0, 15);
    byte foundlt = 0;
    
    for (i = 0; i < 15; i++) {
      char cv = *sv++;
      
      if (cv == '>') {
        tb[i]   = 0;
        foundlt = 1;
        break;
      }
      
      tb[i] = cv;
    }
    
    if (foundlt) {
      if (tb[0] == '#') {
        int ci = 0;
        
        for (ci = 0; ci < 28; ci++) {
          if (strcmp(tb, ag_colorsets[ci]) == 0) {
            if (buf != NULL) {
              if (realescape) {
                snprintf(buf, 15, "%s", tb);
              }
              else {
                color ccolor = ag_getcolorset(ci);
                snprintf(buf, 8, "#%02x%02x%02x", ag_r(ccolor), ag_g(ccolor), ag_b(ccolor));
              }
            }
            
            *ssource = sv;
            return 1;
          }
        }
      }
      
      if (
        (strcmp(tb, "u") == 0) ||
        (strcmp(tb, "/u") == 0) ||
        (strcmp(tb, "i") == 0) ||
        (strcmp(tb, "/i") == 0) ||
        (strcmp(tb, "b") == 0) ||
        (strcmp(tb, "/b") == 0) ||
        (strcmp(tb, "q") == 0) ||
        (strcmp(tb, "/q") == 0) ||
        (strcmp(tb, "*") == 0) ||
        (strcmp(tb, "/*") == 0) ||
        (strcmp(tb, "/#") == 0) ||
        (strcmp(tb, "/@") == 0) ||
        //-- ALIGN
        (strcmp(tb, "@left") == 0) ||
        (strcmp(tb, "@right") == 0) ||
        (strcmp(tb, "@center") == 0) ||
        (strcmp(tb, "@fill") == 0) ||
        ((tb[0] == '#') && ((strlen(tb) == 4) || (strlen(tb) == 7)))
      ) {
        if (buf != NULL) {
          sprintf(buf, "%s", tb);
        }
        
        *ssource = sv;
        return 1;
      }
    }
  }
  
  return 0;
}
//-- Calculate 1 Line Text Width
int ag_txtwidth(const char * ss, byte isbig) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  int w = 0;
  int x = 0;
  int  i = 0;
  char tb[8];
  int off;
  int move = 0;
  int p = 0;
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  char * sams   = alang_ams(ss);
  const char * s = sams;
  
  while ((off = utf8c(s, &s, &move))) {
    if ((move == 1) && (ag_check_escape(&off, &s, NULL, 1, NULL))) {
      continue;
    }
    
    int is_arabic = 0;
    
    if (!is_arabic) {
      if (off == '\t') {
        w += ag_tabwidth(w, isbig);
      }
      else {
        w += ag_fontwidth_kerning(off, p, isbig);
      }
    }
    
    p = off;
  }
  
  free(sams);
  return w;
}
int ag_fontheight(byte isbig) {
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  
  if (isfreetype) {
    return aft_fontheight(isbig);
  }
  
  PNGFONTS * fnt = isbig ? &AG_BIG_FONT : &AG_SMALL_FONT;
  return fnt->fh;
}
//-- Draw Text
byte ag_text(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig) {
  return ag_text_ex(_b, maxwidth, x, y, s, cl_def, isbig, 0);
}
byte ag_textf(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig) {
  return ag_text_ex(_b, maxwidth, x, y, s, cl_def, isbig, 1);
}
byte ag_text_ex(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig, byte forcecolor) {
  return ag_text_exl(_b, maxwidth, x, y, s, cl_def, isbig, forcecolor, 1);
}
byte ag_texts(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig) {
  return ag_text_exl(_b, maxwidth, x, y, s, cl_def, isbig, 0, 0);
}
byte ag_textfs(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig) {
  return ag_text_exl(_b, maxwidth, x, y, s, cl_def, isbig, 1, 0);
}

//############################ NEW TEXT HANDLER
int ag_txt_getline(const char * s, int maxwidth_ori, byte isbig, byte * ischangealign, int * indent, int * next_indent, byte * endofstring) {
  if (maxwidth_ori == 0) {
    return 0;
  }
  
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  if (maxwidth_ori < ag_fontheight(isbig) * 2) {
    maxwidth_ori = ag_fontheight(isbig) * 2;
  }
  
  char tb[15];//-- Escape Data
  int  c = 0; //-- Current Char
  byte o = 0; //-- Previous Char
  int  l = 0; //-- Line String Length
  int  w = 0; //-- Current Width
  int  p = -1; //-- Previous Space Pos
  int  maxwidth = maxwidth_ori - indent[0];
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  int  indentsz = (ag_fontwidth(' ', isbig) * 2) + ag_bulletwidth(isbig); // +ag_fontwidth(isfreetype?0x2022:0xa9,isbig);
  byte fns = 0; //-- No Space Exists
  int  move = 0;
  int  pc = 0;
  
  // while ((c=*s++)){
  while ((c = utf8c(s, &s, &move))) {
    if ((move == 1) && (ag_check_escape(&c, &s, tb, 1, &o))) {
      if (w > 0) {
        if  (
          (strcmp(tb, "/@") == 0) ||
          (strcmp(tb, "@left") == 0) ||
          (strcmp(tb, "@right") == 0) ||
          (strcmp(tb, "@center") == 0) ||
          (strcmp(tb, "@fill") == 0)
        ) {
          if (ischangealign != NULL) {
            ischangealign[0] = 1;
          }
          
          if (*s == '\n') {
            return (l + 3 + strlen(tb));
          }
          
          return l;
        }
        else if ((strcmp(tb, "/q") == 0) || (strcmp(tb, "/*") == 0)) {
          next_indent[0] = indent[0] - indentsz;
          
          if (next_indent[0] < 0) {
            next_indent[0] = 0;
          }
          
          if (fns) {
            if (ischangealign != NULL) {
              ischangealign[0] = 1;
            }
            
            if (*s == '\n') {
              return (l + 3 + strlen(tb));
            }
            
            return l;
          }
          else {
            indent[0] = next_indent[0];
            maxwidth = maxwidth_ori - indent[0];
          }
        }
        else if ((strcmp(tb, "q") == 0) || (strcmp(tb, "*") == 0)) {
          next_indent[0] = indent[0] + indentsz;
          
          if (next_indent[0] > indentsz * 5) {
            next_indent[0] = indentsz * 5;
          }
          
          if (fns) {
            if (ischangealign != NULL) {
              ischangealign[0] = 1;
            }
            
            if (*s == '\n') {
              return (l + 3 + strlen(tb));
            }
            
            return l;
          }
          else {
            indent[0] = next_indent[0];
            maxwidth = maxwidth_ori - indent[0];
          }
        }
      }
      else if ((strcmp(tb, "/q") == 0) || (strcmp(tb, "/*") == 0)) {
        w = 0;
        indent[0] -= indentsz;
        
        if (indent[0] < 0) {
          indent[0] = 0;
        }
        
        next_indent[0] = indent[0];
        maxwidth = maxwidth_ori - indent[0];
      }
      else if ((strcmp(tb, "q") == 0) || (strcmp(tb, "*") == 0)) {
        w = 0;
        indent[0] += indentsz;
        
        if (indent[0] > indentsz * 5) {
          indent[0] = indentsz * 5;
        }
        
        next_indent[0] = indent[0];
        maxwidth = maxwidth_ori - indent[0];
      }
      
      l += 2 + strlen(tb);
      p = l;
    }
    else {
      byte is_arabic = 0;
      
      if (!is_arabic) {
        if (c == '\n') {
          if (ischangealign != NULL) {
            ischangealign[0] = 1;
          }
          
          return l + move;
        }
        else if (c == '\t') {
          w += ag_tabwidth(w, isbig);
        }
        else {
          w += ag_fontwidth_kerning(c, pc, isbig);
        }
        
        // w+=ag_fontwidth(c,isbig);
      }
      
      if (w > maxwidth) {
        if (p == -1) {
          return l;
        }
        
        return p;
      }
      else if ((c == ' ') || (c == '\t')) {
        l += move;
        p = l;
      }
      else if (c == '<') {
        l += move;
        
        if (o) {
          l++;
        }
        
        fns = 1;
      }
      else {
        l += move;
        fns = 1;
      }
      
      pc = c;
    }
    
    o = 0;
  }
  
  endofstring[0] = 1;
  return l;
}
char * ag_substring(const char * s, int len) {
  if (len < 1) {
    return NULL;
  }
  
  char * ln = malloc(len + 1);
  memset(ln, 0, len + 1);
  int i;
  
  for (i = 0; i < len; i++) {
    if ((s[i] == '\n') || (!s[i])) {
      ln[i] = 0;
      break;
    }
    
    ln[i] = s[i];
  }
  
  return ln;
}
int ag_txtheight(int maxwidth, const char * ss, byte isbig) {
  if (maxwidth == 0) {
    return 0;
  }
  
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  int  fheight = ag_fontheight(isbig);
  
  if (fheight == 0) {
    return 0;
  }
  
  if (maxwidth < fheight * 2) {
    maxwidth = fheight * 2;
  }
  
  char * sams   = alang_ams(ss);
  const char * s = sams;
  int indent = 0;
  int lines = 0;
  
  while (*s != 0) {
    int next_indent = indent;
    byte eos = 0;
    int line_width  = ag_txt_getline(s, maxwidth, isbig, NULL, &indent, &next_indent, &eos);
    
    if (line_width == 0) {
      break;
    }
    
    lines++;
    s += line_width;
    indent = next_indent;
    
    if (eos) {
      break;
    }
  }
  
  free(sams);
  return (lines * fheight);
}
void ag_txtxy(int * x, int * y, int maxwidth, const char * ss, byte isbig, int haltat) {
  if (maxwidth == 0) {
    return;
  }
  
  if (!ag_fontready(isbig)) {
    return;
  }
  
  int  fheight = ag_fontheight(isbig);
  
  if (fheight == 0) {
    return;
  }
  
  if (maxwidth < fheight * 2) {
    maxwidth = fheight * 2;
  }
  
  char * sams   = alang_ams(ss);
  
  if (haltat == -1) {
    haltat = strlen(sams);
  }
  
  const char * s = sams;
  int indent = 0;
  int lines = 0;
  int charp = haltat;
  *x        = 0;
  *y        = 0;
  
  while (*s != 0) {
    int next_indent = indent;
    byte eos = 0;
    int line_width  = ag_txt_getline(s, maxwidth, isbig, NULL, &indent, &next_indent, &eos);
    
    if (line_width == 0) {
      break;
    }
    
    charp -= line_width;
    
    if (charp <= 0) {
      char * bf = ag_substring(s, line_width);
      bf[line_width + charp] = 0;
      *x        = ag_txtwidth(bf, isbig);
      free(bf);
      eos = 1;
    }
    else if (eos) {
      char * bf = ag_substring(s, line_width);
      *x        = ag_txtwidth(bf, isbig);
      free(bf);
    }
    
    lines++;
    s += line_width;
    indent = next_indent;
    
    if (eos) {
      break;
    }
  }
  
  free(sams);
  
  if (lines > 0) {
    lines--;
  }
  
  *y = (lines * fheight);
}

/* DRAW TEXT */
byte ag_text_exl(CANVAS * _b, int maxwidth, int x, int y, const char * ss, color cl_def, byte isbig, byte forcecolor, byte multiline) {
  if (maxwidth == 0) {
    return 0;
  }
  
  if (!ag_fontready(isbig)) {
    return 0;
  }
  
  if (_b == NULL) {
    _b = &ag_c;
  }
  
  if (!maxwidth) {
    maxwidth = _b->w - x;
  }
  
  int  fheight = ag_fontheight(isbig);
  
  if (fheight == 0) {
    return 0;
  }
  
  if (maxwidth < fheight * 2) {
    maxwidth = fheight * 2;
  }
  
  byte isfreetype = isbig ? AG_BIG_FONT_FT : AG_SMALL_FONT_FT;
  char * sams   = alang_ams(ss);
  const char * s = sams;
  char tb[8];         //-- Escape Data
  byte bold = 0;      //-- Bold
  byte italic = 0;    //-- Italic
  byte undr = 0;      //-- Underline
  byte algn = 0;      //-- Alignment
  color cl  = cl_def; //-- Current Color
  int  cx   = x;
  int indent = 0;
  
  while (*s != 0) {
    byte chalign   = 0;
    int next_indent = indent;
    byte eos = 0;
    int line_width = ag_txt_getline(s, maxwidth, isbig, &chalign, &indent, &next_indent, &eos);
    
    if (line_width == 0) {
      break;
    }
    
    char * bf = ag_substring(s, line_width);
    
    if (bf != NULL) {
      const char * line_string  = ai_rtrim(bf);
      int lwpx                  = ag_txtwidth(line_string, isbig);
      int ldpx                  = (maxwidth - indent) - lwpx;
      int off                   = 0;
      
      //-- Alignment
      if (algn == 1) {
        cx = ldpx / 2 + x + indent;
      }
      else if (algn == 2) {
        cx = ldpx + x + indent;
      }
      else {
        cx = x + indent;
      }
      
      int first_cx = cx;
      int sp_n    = 0;    //-- space count
      int * sp_v  = NULL; //-- space add sz
      
      if (chalign == 0) {
        if (algn == 3) {
          sp_n = 0;
          int vc = 0;
          byte vf = 0;
          int move = 0;
          const char * lstr = line_string;
          
          //while((vc = *lstr++)){
          while ((vc = utf8c(lstr, &lstr, &move))) {
            if ((move != 1) || (!ag_check_escape(&vc, &lstr, NULL, 1, NULL))) {
              if (vc == '\t') {
                sp_n = 0;
                break;
              }
              else if (vf) {
                if (vc == ' ') {
                  sp_n++;
                }
              }
              else if (vc != ' ') {
                vf = 1;
              }
            }
          }
        }
        
        if (sp_n > 0) {
          sp_v    = malloc(sizeof(int) * sp_n);
          memset(sp_v, 0, sizeof(int) * sp_n);
          int pn  = 0;
          int pz  = lwpx;
          
          while (pz < maxwidth - indent) {
            sp_v[pn]++;
            pz++;
            
            if (++pn > sp_n - 1) {
              pn = 0;
            }
          }
        }
      }
      
      byte first_space = 0;
      int  space_pos  = 0;
      int  move_main  = 0;
      int  pc         = 0;
      
      // while((off = *line_string++)){
      while ((off = utf8c(line_string, &line_string, &move_main))) {
        if ((move_main == 1) && (ag_check_escape(&off, &line_string, tb, 0, NULL))) {
          if (strcmp(tb, "/#") == 0) {
            if (!forcecolor) {
              cl = cl_def;
            }
          }
          else if ((tb[0] == '#') && ((strlen(tb) == 4) || (strlen(tb) == 7))) {
            if (!forcecolor) {
              cl = strtocolor(tb);
            }
          }
          else if (strcmp(tb, "*") == 0) {
            if (indent > 0) {
              int vcx = (first_space) ? cx : first_cx;
              int indentsz = ((ag_fontwidth(' ', isbig) * 2) + ag_bulletwidth(isbig));
              ag_draw_bullet(_b, vcx - (indentsz - ag_fontwidth(' ', isbig)), y, cl, isbig, round(indent / indentsz));
              
              if (!first_space) {
                cx = first_cx;
              }
            }
          }
          else if (strcmp(tb, "/u") == 0) {
            undr = 0;
          }
          else if (strcmp(tb, "u") == 0) {
            undr = 1;
          }
          else if (strcmp(tb, "/b") == 0) {
            bold = 0;
          }
          else if (strcmp(tb, "b") == 0) {
            bold = 1;
          }
          else if (strcmp(tb, "/i") == 0) {
            italic = 0;
          }
          else if (strcmp(tb, "i") == 0) {
            italic = 1;
          }
          else if (strcmp(tb, "@center") == 0) {
            algn = 1;
            cx = ldpx / 2 + x + indent;
            first_cx = cx;
          }
          else if (strcmp(tb, "@right") == 0) {
            algn = 2;
            cx = ldpx + x + indent;
            first_cx = cx;
          }
          else if (strcmp(tb, "@fill") == 0) {
            algn = 3;
            cx = x + indent;
            first_cx = cx;
            
            if (chalign == 0) {
              sp_n = 0;
              int vc = 0;
              byte vf = 0;
              int move = 0;
              const char * lstr = line_string;
              
              while ((vc = utf8c(lstr, &lstr, &move))) {
                if ((move != 1) || (!ag_check_escape(&vc, &lstr, NULL, 1, NULL))) {
                  if (vc == '\t') {
                    sp_n = 0;
                    break;
                  }
                  else if (vf) {
                    if (vc == ' ') {
                      sp_n++;
                    }
                  }
                  else if (vc != ' ') {
                    vf = 1;
                  }
                }
              }
              
              if (sp_n > 0) {
                sp_v    = malloc(sizeof(int) * sp_n);
                memset(sp_v, 0, sizeof(int) * sp_n);
                int pn  = 0;
                int pz  = lwpx;
                
                while (pz < maxwidth - indent) {
                  sp_v[pn]++;
                  pz++;
                  
                  if (++pn > sp_n - 1) {
                    pn = 0;
                  }
                }
              }
            }
          }
          else if ((strcmp(tb, "@left") == 0) || (strcmp(tb, "/@") == 0)) {
            algn = 0;
            cx = x + indent;
            first_cx = cx;
          }
        }
        else {
          int fwidth = 0;
          
          if (off == '\t') {
            fwidth = ag_tabwidth(cx - x, isbig);
          }
          else {
            int krn = 0;
            
            if (isfreetype) {
              krn = aft_kern(off, pc, isbig);
            }
            
            fwidth = ag_fontwidth(off, isbig) + krn;
            
            if (isfreetype && aft_isrtl(off, 0)) {
              const char * rtl_line_string  = line_string;
              const char * rtl_last_string  = line_string;
              int rtl_last_off              = off;
              int rtl_off                   = off;
              int rtl_width                 = 0;
              int rtl_length                = 0;
              int rtl_poff                  = pc;
              int rtl_spacepos              = space_pos;
              int rtl_out[1024];
              int rtl_fwidth[1024];
              memset(rtl_out, 0, sizeof(int) * 1024);
              memset(rtl_fwidth, 0, sizeof(int) * 1024);
              
              do {
                int rtl_char_w = ag_fontwidth(rtl_off, isbig) + aft_kern(rtl_off, rtl_poff, isbig);
                
                if (rtl_off == ' ') {
                  if (sp_n > rtl_spacepos) {
                    rtl_char_w += sp_v[rtl_spacepos];
                    rtl_spacepos++;
                  }
                }
                
                rtl_width += rtl_char_w;
                rtl_fwidth[rtl_length] = rtl_char_w;
                rtl_out[rtl_length++] = rtl_off;
                rtl_poff              = rtl_off;
                rtl_last_off          = rtl_off;
                rtl_last_string       = rtl_line_string;
                rtl_off = utf8c(rtl_line_string, &rtl_line_string, &move_main);
                
                if ((aft_isrtl(rtl_off, 1) == 0) || (rtl_off == '<')) {
                  break;
                }
                
                if (rtl_length > 1023) {
                  break;
                }
              }
              while (rtl_off != 0);
              
              int rtl_draw_i  = 0;
              int rtl_pos     = cx + rtl_width;
              
              for (rtl_draw_i = 0; rtl_draw_i < rtl_length; rtl_draw_i++) {
                int fxw = rtl_fwidth[rtl_draw_i];
                int fch = rtl_out[rtl_draw_i];
                rtl_pos -= fxw;
                
                if (fch != ' ') {
                  aft_drawfont(_b, isbig, fch, rtl_pos, y, cl, undr, bold, italic, 1);
                }
              }
              
              off          = rtl_last_off;
              fwidth      += rtl_width;
              line_string  = rtl_last_string;
            }
            else {
              ag_drawchar_ex(_b, cx + krn, y, off, cl, isbig, undr, bold, italic);
            }
          }
          
          pc = off;
          
          if (first_space) {
            if (off == ' ') {
              if (sp_n > space_pos) {
                fwidth += sp_v[space_pos];
                space_pos++;
              }
            }
          }
          else if (off != ' ') {
            first_space = 1;
          }
          
          cx += fwidth;
        }
      }
      
      if (sp_v != NULL) {
        free(sp_v);
      }
      
      free(bf);
    }
    
    if (!multiline) {
      break;
    }
    
    indent = next_indent;
    y += fheight;
    s += line_width;
    
    if (eos) {
      break;
    }
  }
  
  free(sams);
  return 1;
}

/* SCREENSHOT (Lossless PNG via libpng 1.6.59) */
static int ag_takescreenshoot_n = 1;
void ag_takescreenshoot() {
  char filename[320];
  byte use_sdcard = 0;

  if (access("/sdcard", W_OK) == 0) {
    create_directory("/sdcard/Pictures");
    create_directory("/sdcard/Pictures/AROMA-Next");
    if (access("/sdcard/Pictures/AROMA-Next", W_OK) == 0) {
      use_sdcard = 1;
    }
  }

  do {
    if (use_sdcard) {
      snprintf(filename, sizeof(filename), "/sdcard/Pictures/AROMA-Next/AROMA-Next-%03d.png", ag_takescreenshoot_n++);
    }
    else {
      snprintf(filename, sizeof(filename), "%s.screenshot-%03d.png", getArgv(1), ag_takescreenshoot_n++);
    }
  }
  while (file_exists(filename));

  byte ok = apng_save_rgb565(filename, &ag_c);
  if (!ok && use_sdcard) {
    snprintf(filename, sizeof(filename), "%s.screenshot-%03d.png", getArgv(1), ag_takescreenshoot_n++);
    ok = apng_save_rgb565(filename, &ag_c);
  }

  if (ok) {
    LOGS("Saved PNG screenshot \"%s\"\n", filename);

    byte * saved = (byte *) malloc(ag_c.sz);
    if (saved != NULL) {
      ag_refreshlock = 1;
      memcpy(saved, ag_c.data, ag_c.sz);
      int fw = agdp() * 2;
      if (fw < 4) fw = 4;
      ag_rectopa(&ag_c, 0, 0, ag_c.w, ag_c.h, AG_COLOR_WHITE, 110);
      ag_rect(&ag_c, 0, 0, ag_c.w, fw, AG_COLOR_WHITE);
      ag_rect(&ag_c, 0, ag_c.h - fw, ag_c.w, fw, AG_COLOR_WHITE);
      ag_rect(&ag_c, 0, 0, fw, ag_c.h, AG_COLOR_WHITE);
      ag_rect(&ag_c, ag_c.w - fw, 0, fw, ag_c.h, AG_COLOR_WHITE);
      ag_sync();
      usleep(95000);
      memcpy(ag_c.data, saved, ag_c.sz);
      ag_mark_dirty_all(&ag_c);
      ag_sync();
      ag_refreshlock = 0;
      free(saved);
    }
  }
}

