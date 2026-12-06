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
 * Main AROMA Installer HEADER
 *
 */

#ifndef __AROMA_H__
#define __AROMA_H__

//
// Common Headers, Always Used
//
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <minutf8.h>
#include <pthread.h>

//
// Freetype Headers
//
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_IDS_H
#include <freetype/ftsynth.h>
#include FT_GLYPH_H

//
// ARM NEON SIMD (arm64-v8a & armeabi-v7a)
//
#if defined(__ARM_NEON) || defined(__ARM_NEON__) || defined(__aarch64__)
#include <arm_neon.h>
#ifndef AROMA_HAVE_NEON
#define AROMA_HAVE_NEON 1
#endif
#endif

#include "aroma_mem.h"

// Defined in build command
// #define _AROMA_NODEBUG

//#######################################################//
//##                                                   ##//
//##               LIST OF DEFINITIONS                 ##//
//##                                                   ##//
//#######################################################//

//
// Common Data Type
//
#define byte              unsigned char
#define dword             unsigned int
#define word              unsigned short
#define color             uint32_t
typedef uint64_t          colorpair;
#define AG_COLOR_BLACK    ((color) 0xFF000000U)
#define AG_COLOR_WHITE    ((color) 0xFFFFFFFFU)
#define AG_PACK_COLORPAIR(lo, hi) (((colorpair)(uint32_t)(lo)) | (((colorpair)(uint32_t)(hi)) << 32))
#define AG_LO_COLOR(p)    ((color)((p) & 0xFFFFFFFFULL))
#define AG_HI_COLOR(p)    ((color)(((p) >> 32) & 0xFFFFFFFFULL))


//
// AROMA Main Configurations
//
#ifndef AROMA_NAME
#define AROMA_NAME        "AROMA-Next-Installer"
#endif
#ifndef AROMA_VERSION
#define AROMA_VERSION     "26.12"
#endif
#ifndef AROMA_BUILD
#define AROMA_BUILD       "2026.12.01"
#endif
#ifndef AROMA_BUILD_CN
#define AROMA_BUILD_CN    "NextGen"
#endif
#define AROMA_BUILD_L     "Bandung - Indonesia / Bavaria - Germany"
#define AROMA_BUILD_A     "Support: Miustone - XDA & Github"
#define AROMA_BUILD_URL   "https://github.com/Miustone/AROMA-Next-Installer"
#define AROMA_COPY        "2013 amarullz | 2026 Miustone"

//-- Temporary Dir - Runtime resolved (Recovery: /tmp/aroma, Booted Android BOOTMODE=1: /dev/tmp/aroma or $AROMA_TMP)
#define AROMA_SYSTMP      "/tmp"
const char * aroma_tmp_dir(void);
const char * aroma_tmp_s_dir(void);
const char * aroma_install_log_path(void);
const char * aroma_install_txt_path(void);
#define AROMA_TMP         aroma_tmp_dir()
#define AROMA_TMP_S       aroma_tmp_s_dir()

#define AROMA_DIR         "META-INF/com/google/android/aroma"
#define AROMA_CFG         "META-INF/com/google/android/aroma-config"
#define AROMA_UPDATESCRPT "META-INF/com/google/android/updater-script"
#define AROMA_ORIB        "META-INF/com/google/android/update-binary-installer"
#define AROMA_MAGISK_ORIB "META-INF/com/google/android/magisk-installer"
#define AROMA_FRAMEBUFFER "/dev/graphics/fb0"
#define AROMA_FRAMEBUFFER_ALT "/dev/fb0"
#define AROMA_EXIT_NO_DISPLAY 77
#define AROMA_INSTALL_LOG aroma_install_log_path()
#define AROMA_INSTALL_TXT aroma_install_txt_path()
#define AROMA_THEME_CNT   24

//-- Native Volume Key Selector Engine (BOOTMODE=1 / Headless Fallback)
void a_set_volkey_mode(byte enabled);
byte a_volkey_mode(void);
void a_set_config_only_mode(byte enabled);
byte a_config_only_mode(void);
void a_set_plain_output(byte enabled);
byte a_plain_output(void);
byte a_volkey_install_stopped(void);
void a_set_preset_file(const char * path);
const char * a_get_preset_file(void);
int  avk_init_input(void);
void avk_close_input(void);
int  avk_wait_key(void);
void avk_print_lines(const char * text);
void avk_printf(const char * fmt, ...);
void avk_viewbox(byte isplain, int argc, char ** args, byte can_back, byte * out_back, byte * out_checked);
void avk_textbox(byte isplain, int argc, char ** args, byte can_back, byte * out_back, byte * out_exit);
void avk_alert(int argc, char ** args);
byte avk_confirm(int argc, char ** args);
void avk_textdialog(int argc, char ** args);
void avk_menubox(int argc, char ** args, const char * prop_path, byte can_back, byte * out_back);
void avk_selectbox(int argc, char ** args, const char * prop_path, byte can_back, byte * out_back);
void avk_checkbox(int argc, char ** args, const char * prop_path, byte can_back, byte * out_back);
void avk_form(int argc, char ** args, const char * prop_path, byte can_back, byte * out_back);
void avk_slider(int argc, char ** args, const char * prop_path, byte can_back, byte * out_back);
void avk_inputbox(int argc, char ** args, const char * prop_path, byte can_back, byte * out_back, char * out_val, size_t out_sz);
void avk_summary(const char * title, const char * desc, const char * body, byte can_back, byte * out_back);
int  avk_run_install(const char * title, const char * desc);


//-- CALIB MATRIX
typedef struct {
  float An;     /* A = An/Divider */
  float Bn;     /* B = Bn/Divider */
  float Cn;     /* C = Cn/Divider */
  float Dn;     /* D = Dn/Divider */
  float En;     /* E = En/Divider */
  float Fn;     /* F = Fn/Divider */
  float Divider;
} AW_CALIBMATRIX, *AW_CALIBMATRIXP;
typedef struct {
  float x;
  float y;
} AW_CALIBPOINT, *AW_CALIBPOINTP;

//
// AROMA Canvas Structure
//
typedef struct {
  int     w;       // Width
  int     h;       // Height
  int     sz;      // Data Size (w * h * sizeof(color))
  color * data;    // 32-bit ARGB8888 Data
  int     dirty_x1;
  int     dirty_y1;
  int     dirty_x2;
  int     dirty_y2;
  byte    dirty;
} CANVAS;

//
// AROMA Assosiative Array Structure
//
typedef struct {
  char * key;
  char * val;
} AARRAY_ITEM, * AARRAY_ITEMP;

typedef struct {
  int length;
  AARRAY_ITEMP items;
} AARRAY, * AARRAYP;

AARRAYP   aarray_create();
char   *  aarray_get(AARRAYP a, char * key);
byte      aarray_set(AARRAYP a, char * key, char * val);
byte      aarray_del(AARRAYP a, char * key);
byte      aarray_free(AARRAYP a);

//
// AROMA PNG Canvas Structure
//
typedef struct {
  int     w;       // Width
  int     h;       // Height
  int     s;       // Buffer Size
  byte    c;       // Channels
  byte  * r;       // Red Channel
  byte  * g;       // Green Channel
  byte  * b;       // Blue Channel
  byte  * a;       // Alpha Channel
} PNGCANVAS, * PNGCANVASP;



//
// AROMA PNG Font Canvas Structure
//
typedef struct {
  byte    loaded;    // Font is Loaded
  int     fx[96];    // Font X Positions
  byte    fw[96];    // Font Width
  byte    fh;        // Font Height
  int     w;         // Png Width
  int     h;         // Png Height
  int     s;         // Buffer Size
  byte    c;         // Channels
  byte  * d;         // Fonts Alpha Channel
} PNGFONTS;

//
// AROMA ZIP Memory Structure
//
typedef struct {
  int sz;         // Data Size
  byte * data;    // Data
} AZMEM;

//
// AROMA FREETYPE GLYPH CACHE
//
typedef struct {
  FT_Glyph  g;
  byte      w;    // width
  byte      init; // cached
} AFTGLYPH, * AFTGLYPHP;

//
// AROMA FREETYPE FONT FACE
//
typedef struct {
  FT_Face     face;
  AFTGLYPHP   cache;
  long        cache_n;
  byte        kern;
  byte    *   mem;
} AFTFACE, * AFTFACEP;

//
// AROMA FREETYPE FAMILY
//
typedef struct {
  //-- Face Holder
  AFTFACEP  faces;
  int       facen;
  
  //-- General Info
  byte      s;
  byte      p;
  byte      h;
  byte      y;
  byte      init;
} AFTFAMILY, * AFTFAMILYP;

//
// AROMA Touch & Event Structure
//
typedef struct {
  int   x;        // Touch X
  int   y;        // Touch Y
  int   d;        // Down State
  int   k;        // Key Code
  dword msg;      // Window Message for postmessage
} ATEV;


//
// Math Macro
//
#define max(a,b) ((a>=b)?a:b)
#define min(a,b) ((a<=b)?a:b)
#define LOWORD(l) ((word)(l))
#define HIWORD(l) ((word)(((dword)(l) >> 16) & 0xFFFF))
#define MAKEDWORD(a, b) ((dword) (((word) (a)) | ((dword) ((word) (b))) << 16))

//
// AROMA Graphic Pixel Macro (Native 32-bit ARGB8888: 0xAARRGGBB)
//

#define ag_a(rgb)           ((byte) (((uint32_t)(rgb) >> 24) & 0xFFu))
#define ag_r(rgb)           ((byte) (((uint32_t)(rgb) >> 16) & 0xFFu))
#define ag_g(rgb)           ((byte) (((uint32_t)(rgb) >> 8)  & 0xFFu))
#define ag_b(rgb)           ((byte) (((uint32_t)(rgb))       & 0xFFu))
#define ag_rgba(r,g,b,a)    ((color) ((((uint32_t)(byte)(a)) << 24) | (((uint32_t)(byte)(r)) << 16) | (((uint32_t)(byte)(g)) << 8) | ((uint32_t)(byte)(b))))
#define ag_rgb(r,g,b)       ag_rgba((r), (g), (b), 0xFFu)

dword ag_rgba32(byte r, byte g, byte b, byte a);
dword ag_rgb32(byte r, byte g, byte b);
byte ag_r32(dword rgb);
byte ag_g32(dword rgb);
byte ag_b32(dword rgb);
byte ag_a32(dword rgb);

#define ag_close_r(r)       ((byte)(r))
#define ag_close_g(g)       ((byte)(g))
#define ag_close_b(b)       ((byte)(b))
#define ag_rgbto32(rgb)     ((dword)(rgb))
#define ag_rgbto16(rgb)     ((word) (((((uint32_t)ag_r(rgb)) >> 3) << 11) | ((((uint32_t)ag_g(rgb)) >> 2) << 5) | (((uint32_t)ag_b(rgb)) >> 3)))
#define ag_16to32(px16)     ag_rgb((byte)(((((uint32_t)(px16) >> 11) & 0x1Fu) << 3) | ((((uint32_t)(px16) >> 11) & 0x1Fu) >> 2)), \
                                   (byte)(((((uint32_t)(px16) >> 5)  & 0x3Fu) << 2) | ((((uint32_t)(px16) >> 5)  & 0x3Fu) >> 4)), \
                                   (byte)(((((uint32_t)(px16))       & 0x1Fu) << 3) | ((((uint32_t)(px16))       & 0x1Fu) >> 2)))


void ag_takescreenshoot();
byte file_exists(const char * file);

//
// AROMA Touch Event Code
//
#define ATEV_DOWN     1
#define ATEV_UP       2
#define ATEV_LEFT     3
#define ATEV_RIGHT    4
#define ATEV_SELECT   5
#define ATEV_BACK     6
#define ATEV_MENU     7
#define ATEV_HOME     8
#define ATEV_MOUSEDN  9
#define ATEV_MOUSEUP  10
#define ATEV_MOUSEMV  11
#define ATEV_SEARCH   12
#define ATEV_MESSAGE  30
#define KEY_CENTER    232


//
// AROMA Kinetic Library Structures
//
#define AKINETIC_HISTORY_LENGTH     4
#define AKINETIC_DAMPERING          0.98              // Gravity
typedef struct  {
  byte    isdown;                                     // Is Touch Down
  double  velocity;                                   // Fling Velocity
  int     previousPoints[AKINETIC_HISTORY_LENGTH];    // Touch Y Pos History
  long    previousTimes[AKINETIC_HISTORY_LENGTH];     // Touch Time History
  byte    history_n;                                  // Number of Touch History
} AKINETIC;


//
// AROMA Window Message - In DWORD (4bytes)
//
// m = message, d = draw, l = don't lost focus, h = high value
#define aw_msg(m,d,l,h) ((dword)((((h)&0xff)<<24)|(((l)&0xff)<<16)|(((d)&0xff)<<8)|((m)&0xff)))
#define aw_gm(msg)      ((byte) (msg))
#define aw_gd(msg)      ((byte) (((word) (msg))>>8))
#define aw_gl(msg)      ((byte) ((msg) >> 16))
#define aw_gh(msg)      ((byte) (((dword) (msg))>>24))


//
// AROMA Main Configuration Structure
//
typedef struct  {
  // Colors
  color winbg;                // Window Background
  color winbg_g;              // Window Background Gradient
  color winfg;                // Window Foreground
  color winfg_gray;           // Window Foreground
  color dialogbg;             // Dialog Background
  color dialogbg_g;           // Dialog Background Gradient
  color dialogfg;             // Dialog Foreground
  color textbg;               // Text / List Background
  color textfg;               // Text / List Font Color
  color textfg_gray;          // List Grayed Font Color ( List Description )
  color controlbg;            // Control/Button Background
  color controlbg_g;          // Control/Button Background Gradient
  color controlfg;            // Control/Button Font Color
  color selectbg;             // Selected Item/Control Background
  color selectbg_g;           // Selected Item/Control Background Gradient
  color selectfg;             // Selected Item/Control Font Color
  color titlebg;              // Title Background
  color titlebg_g;            // Title Background Gradient
  color titlefg;              // Title Font Color
  color dlgtitlebg;           // Dialog Title Background
  color dlgtitlebg_g;         // Dialog Title Background Gradient
  color dlgtitlefg;           // Dialog Title Font Color
  color navbg;                // Scrollbar Color
  color navbg_g;              // Navigation Bar Background
  color scrollbar;            // Navigation Bar Background Gradient
  color border;               // Border Color
  color border_g;             // Border Color Gradient
  color progressglow;         // Progress Bar Glow Color
  
  // Property
  byte  roundsz;              // Control Rounded Size
  byte  btnroundsz;           // Button Control Rounded Size
  byte  winroundsz;           // Window Rounded Size
  byte  vibrate;              // Vibrate Intense
  
  // Transition
  byte  fadeframes;           // Number of Frame used for Fade Transition
  char  icon_next[128];
  char  icon_back[128];
  
  // Common Text
  char  text_ok[64];          // OK
  char  text_next[64];        // Next >
  char  text_back[64];        // < Back
  
  char  text_yes[64];         // Yes
  char  text_no[64];          // No
  char  text_about[64];       // About
  char  text_calibrating[64]; // Calibration Tools
  char  text_quit[64];        // Quit
  char  text_quit_msg[128];   // Quit Message
  
  // ROM Text
  char rom_name[128];          // ROM Name
  char rom_version[128];       // ROM Version
  char rom_author[128];        // ROM Author
  char rom_device[128];        // ROM Device Name
  char rom_date[128];          // ROM Date
  
  // CUSTOM KEY
  int ckey_up;
  int ckey_down;
  int ckey_select;
  int ckey_back;
  int ckey_menu;
  
  // THEME
  PNGCANVASP theme[AROMA_THEME_CNT];
  byte       theme_9p[AROMA_THEME_CNT];
  char themename[64];
} AC_CONFIG;



//
// AROMA Window Control Callback Typedef
//
typedef dword (*AC_ONINPUT)(void *, int, ATEV *);
typedef void  (*AC_ONBLUR)(void *);
typedef byte  (*AC_ONFOCUS)(void *);
typedef void  (*AC_ONDRAW)(void *);
typedef void  (*AC_ONDESTROY)(void *);


//
// AROMA Window Structure
//
typedef struct {
  byte          isActived;    // Active & Showed
  CANVAS    *   bg;           // Background Canvas
  CANVAS        c;            // Window drawing canvas
  void    **    controls;     // Child Controls
  int           controln;     // Number of Controls
  int           threadnum;    // Number of running thread
  int           focusIndex;   // Child Focus Index
  int           touchIndex;   // Child Touch Index
} AWINDOW, *AWINDOWP;


//
// AROMA Control Structure
//
typedef struct {
  AWINDOWP      win;          // Parent Window
  AC_ONDESTROY  ondestroy;    // On Destroy Callback
  AC_ONINPUT    oninput;      // On Input Callback
  AC_ONDRAW     ondraw;       // On Draw Callback
  AC_ONBLUR     onblur;       // On Blur Callback
  AC_ONFOCUS    onfocus;      // On Focus Callback
  int           x;            // Control X
  int           y;            // Control Y
  int           w;            // Control Width
  int           h;            // Control Height
  byte          forceNS;      // Force to Stop Scroll
  void     *    d;            // Control Specific Data
} ACONTROL, *ACONTROLP;


//#######################################################//
//##                                                   ##//
//##                LIST OF FUNCTIONS                  ##//
//##                                                   ##//
//#######################################################//

//
// AROMA Root Functions
//
FILE   *  apipe();        // Recovery pipe to communicate the command
byte      aui_start();    // Start AROMA UI
char   *  aui_readfromfs(char * name);
char   *  aui_readfromzip(char * name);
char   *  getArgv(int id);
void a_reboot(byte rtype, char * type);
byte a_reboot_pending(void);

//
// AROMA Languages Functions
//
void alang_release();
byte alang_load(char * z);
char * alang_ams(const char * str);
void acfg_reset_text();
char * alang_get(char * key);

//
// AROMA Zip Functions
//
byte      az_init(const char * filename);                               // Init Zip Archive
void      az_close();                                                   // Release Zip Archive
byte      az_entry_exists(const char * zpath);                          // Check Zip Entry Exists
byte      az_readmem(AZMEM * out, const char * zpath, byte bytesafe);   // Read Zip Item into Memory
byte      az_extract(const char * zpath, const char * dest);            // Extract Zip Item into Filesystem


//-- UI Functions
char * aui_parsepropstring(char * buffer, char * key);
char * aui_readfromzip(char * name);
void aui_drawnav(CANVAS * bg, int x, int y, int w, int h);
void aui_calc_nav_geom(int nav_h, int * left_x, int * btn_w);
char * aui_getvar(char * name);


//-- .9.png struct
typedef struct {
  int x;  //-- Strect X
  int y;  //-- Strect Y
  int w;  //-- Strect Width
  int h;  //-- Strect Height
  
  int t;  //-- Padding Top
  int l;  //-- Padding Left
  int b;  //-- Padding Bottom
  int r;  //-- Padding Right
} APNG9, *APNG9P;


PNGCANVAS * aui_back_icon();
PNGCANVAS * aui_next_icon();
PNGCANVAS * aui_menu_icon();


//
// AROMA PNG Functions
//
byte      apng_load(PNGCANVAS * pngcanvas, char * imgname);       // Load PNG From Zip Item
byte      apng_save_rgb565(const char * filepath, const CANVAS * cv); // Save Canvas as Lossless PNG
void      apng_close(PNGCANVAS * pngcanvas);                            // Release PNG Memory
byte      apng_draw(CANVAS * _b, PNGCANVAS * p, int xpos, int ypos);    // Draw PNG Into Canvas
byte apng_stretch(
  CANVAS * _b,
  PNGCANVAS * p,
  int dx,
  int dy,
  int dw,
  int dh,

  int sx,
  int sy,
  int sw,
  int sh
);
byte apng9_calc(PNGCANVAS * p, APNG9P v, byte with_pad);
byte apng9_draw(
  CANVAS * _b,
  PNGCANVAS * p,
  int dx,
  int dy,
  int dw,
  int dh,
  APNG9P v,
  byte with_pad
);

//
// AROMA Freetype Wrapper
//
byte    aft_isrtl(int c, byte checkleft);
byte    aft_fontready(byte isbig);
byte    aft_open();
byte    aft_close();
int     aft_kern(int c, int p, byte isbig);
int     aft_fontwidth(int c, byte isbig);
int     aft_spacewidth(byte isbig);
byte    aft_fontheight(byte isbig);
byte    aft_load(const char * source_name, int size, byte isbig, char * relativeto);
// byte    aft_drawfont(CANVAS * _b, byte isbig, int fpos, int xpos, int ypos, color cl,byte underline,byte bold);
byte aft_drawfont(CANVAS * _b, byte isbig, int fpos, int xpos, int ypos, color cl, byte underline, byte bold, byte italic, byte lcd);
// byte    aft_loadfont(char * zpath, byte size, byte isbig);
//
// AROMA PNG Font Functions
//
byte      apng_loadfont(PNGFONTS * pngfont, const char * imgname);      // Load PNG Font From Zip Item
void      apng_closefont(PNGFONTS * p);                                 // Release PNG Font Memory
byte      apng_drawfont(CANVAS * _b, PNGFONTS * p, byte fpos,           // Draw PNG Font Into Canvas
                        int xpos, int ypos, color cl, byte underline, byte bold);
byte      apng_draw_ex(CANVAS * _b, PNGCANVAS * p, int xpos,            // Draw PNG Font Into Canvas
                       int ypos, int sxpos, int sypos, int sw, int sh);            // With Extra Arguments

//
// AROMA Graphic Function
//
byte      ag_isfreetype(byte isbig);
byte      ag_fontready(byte isbig);
CANVAS  * agc();          // Get Main AROMA Graph Canvas
byte      ag_init();      // Init AROMA Graph and Framebuffers
byte      ag_backend();   // Get active display backend (0=none, 1=fbdev, 2=drm)
void      ag_close_thread(); // Close Graph Thread
void      ag_close();     // Close AROMA Graph and Framebuffers
void      ag_changecolorspace(int r, int g, int b, int a); // Change Color Space

void      ag_sync();                        // Sync Main Canvas with Framebuffer
int       agw();                            // Get Logical Display X Resolution (rotation-aware)
int       agh();                            // Get Logical Display Y Resolution (rotation-aware)
int       ag_phys_w();                      // Get Physical Panel X Resolution
int       ag_phys_h();                      // Get Physical Panel Y Resolution
void      ag_set_rotation(int deg);         // Full Screen + UI Rotation (0, 90, 180, 270)
int       ag_get_rotation(void);
int       agdp();                           // Get Device Pixel Size (WVGA = 3, HVGA = 2)
void      set_agdp(int dp);                 // Force Graphic Device Pixel Size
int       ag_get_base_dp(void);             // Unscaled balanced DP for current display
int       ag_get_ui_scale(void);            // Active UI scale percentage (100 = Balanced Auto)
int       ag_calc_scaled_dp(int pct);       // Compute effective DP for given UI scale %
void      ag_set_ui_scale(int pct);         // Set UI scale percentage and update active DP
void      ag_sync_fade(int frame);          // Transition Sync - Async
void      ag_sync_fade_wait(int frame);     // Transition Sync - Sync
void      ag_sync_force();                  // Force to Sync
void      ag_setbusy();                     // Set Display to show Please Wait Progress
void      ag_setbusy_withtext(char * text); // Display Busy Progress with Custom Text

//
// AROMA Canvas Functions
//
void ag_canvas(CANVAS * c, int w, int h); // Create Canvas
void ag_ccanvas(CANVAS * c);              // Release Canvas
void ag_blank(CANVAS * c);                // Set Blank into Canvas memset(0)


//
// AROMA Canvas Manipulation Functions
//
color  *  agxy(CANVAS * _b, int x, int y);                            // Get Pixel Pointer
byte      ag_setpixel(CANVAS * _b, int x, int y, color cl);           // Set Pixel Color
byte      ag_subpixel(CANVAS * _b, int x, int y, color cl, byte l);   // Set Pixel Color with Opacity


//
// AROMA Canvas Drawing Functions
//
byte      ag_rect(CANVAS * _b, int x, int y, int w, int h, color cl); // Draw Solid Rectangle
byte      ag_rectopa(CANVAS * _b, int x, int y, int w, int h,         // Draw Solid Rectangle with Opacity
                     color cl, byte l);
byte      ag_draw(CANVAS * dc, CANVAS * sc, int dx, int dy);          // Draw Canvas to Canvas
byte      ag_draw_ex(CANVAS * dc, CANVAS * sc, int dx, int dy,        // Draw Canvas to Canvas + Extra Arguments
                     int sx, int sy, int sw, int sh);
byte      ag_roundgrad(CANVAS * _b, int x, int y, int w, int h,       // Draw Rounded & Gradient Rectangle
                       color cl1, color cl2, int roundsz);
byte      ag_roundgrad_ex(CANVAS * _b, int x, int y, int w, int h,    // Draw Rounded & Gradient Rectangle
                          color cl1, color cl2, int roundsz, byte tlr,              // With Extra Arguments
                          byte trr, byte blr, byte brr);
byte ag_draw_strecth(
  CANVAS * d,
  CANVAS * s,
  int dx,
  int dy,
  int dw,
  int dh,
  int sx,
  int sy,
  int sw,
  int sh
);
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
);
byte ag_draw_opa(
  CANVAS * d,
  CANVAS * s,
  int dx,
  int dy,
  byte alpha,
  byte withdest
);
void ag_dither(byte * qe, int qp, int qx, int dthx, int dthy, int dthw, int dthh, byte r, byte g, byte b);
color ag_dodither(int x, int y, dword col);
color ag_dodither_rgb(int x, int y, byte sr, byte sg, byte sb);

void ag_mark_dirty(CANVAS * c, int x, int y, int w, int h);
void ag_mark_dirty_all(CANVAS * c);
void ag_clear_dirty(CANVAS * c);
byte ag_blur(CANVAS * d, CANVAS * s, int radius);

//
// AROMA Color Calculator Functions
//
color     ag_subpixelget(CANVAS * _b, int x, int y, color cl, byte l); // Calculate Color Opacity with Canvas Pixel
color     ag_calculatealpha(color dcl, color scl, byte l);            // Calculate 2 Colors with Opacity
color     strtocolor(char * c);                                       // Convert String Hex Color #fff,#ffffff to color
color     ag_getcolorset(int color_index);
colorpair ag_calchighlight(color c1, color c2);
colorpair ag_calcpushlight(color c1, color c2);
color     ag_calpushad(color c_g);
color     ag_calculatecontrast(color c, float intensity);

//
// AROMA PNG Font Functions
//
int   ag_fontheight(byte isbig);                      // Get Font Height
byte  ag_loadsmallfont(char * fontname, byte is_freetype, char * relativeto); // Load Small Font From Zip
byte  ag_loadbigfont(char * fontname, byte is_freetype, char * relativeto); // Load Big Font From Zip
void  ag_closefonts();                                // Release Big & Small Fonts
byte  ag_drawchar(CANVAS * _b, int x, int y, int c,  // Draw Character into Canvas
                  color cl, byte isbig);
//byte ag_drawchar_ex(CANVAS *_b,int x, int y, int c, color cl, byte isbig, byte underline, byte bold);
byte ag_drawchar_ex(CANVAS * _b, int x, int y, int c, color cl, byte isbig, byte underline, byte bold, byte italic);
byte  ag_text(CANVAS * _b, int maxwidth, int x, int y, // Draw String into Canvas
              const char * s, color cl, byte isbig);
byte  ag_textf(CANVAS * _b, int maxwidth, int x, int y, // Draw String into Canvas
               const char * s, color cl, byte isbig);        // Force Default Color

byte ag_text_ex(CANVAS * _b, int maxwidth, int x, int y, // Draw String into Canvas
                const char * s, color cl_def, byte isbig,     // With Extra Arguments
                byte forcecolor);
int   ag_txtheight(int maxwidth,                      // Calculate String Height to be drawn
                   const char * s, byte isbig);
int   ag_txtwidth(const char * s, byte isbig);        // Calculate String Width to be drawn
int  ag_tabwidth(int x, byte isbig);
byte ag_fontwidth(int c, byte isbig);               // Calculate font width for 1 character
byte ag_texts(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig);
byte ag_textfs(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig);
byte ag_text_exl(CANVAS * _b, int maxwidth, int x, int y, const char * s, color cl_def, byte isbig, byte forcecolor, byte multiline);
//
// AROMA EVENTS & Input Functions
//   NOTE: Contains Others Works
//         Modified from "minui/events.c"
//         Copyright (C) 2007 The Android Open Source Project
//         Licensed under the Apache License
//
/*
int atouch_gethack();
void atouch_sethack(int t);
*/
struct  input_event;
/*
void    atouch_set_calibrate(float dx, int ax, float dy, int ay);
void    atouch_matrix_calibrate(AW_CALIBMATRIXP matrix);
*/
int     atouch_wait(ATEV * atev);
int     atouch_wait_ex(ATEV * atev, byte calibratingtouch);
byte    atouch_send_message(dword msg);
void    set_vibrate_rate(byte rate);
int     vibrate(int timeout_ms);
void    ui_init();
int     ev_init(void);
void    ev_exit(void);
int     ev_get(struct input_event * ev, unsigned dont_wait);
int     ui_wait_key();
int     ui_key_pressed(int key);
void    ui_clear_key_queue();
void    ui_clear_key_queue_ex();
int     touchX();
int     touchY();
int     ontouch();
void    set_key_pressed(int key, char val);
int     atmsg();

//
// AROMA System Library Functions
//
byte alib_copy(char * src, char * dst);
int * ai_rtrimw(int * chr, int len);
char * ai_rtrim(char * chr);
char * ai_trim(char * chr);
byte  ismounted(char * path);
byte alib_disksize(const char * path, unsigned long * ret, int division);
int   alib_diskusage(const char * path);
byte alib_diskfree(const char * path, unsigned long * ret, int division);
void  alib_exec(char * cmd, char * arg);
void  create_directory(const char * path);
int   remove_directory(const char * path);
long  alib_tick();
long aTick();
void aSleep(long ms);

//
// AROMA Kinetic Calculator Functions
//
void  akinetic_downhandler(AKINETIC * p, int mouseY);
int   akinetic_movehandler(AKINETIC * p, int mouseY);
byte  akinetic_uphandler(AKINETIC * p, int mouseY);
int   akinetic_fling(AKINETIC * p);
int   akinetic_fling_dampered(AKINETIC * p, float dampersz);

//
// Customization Functions
//
AC_CONFIG * acfg();           // Get Config Structure
void        acfg_init();      // Set Default Config
void acfg_init_ex(byte themeonly);

//
// AROMA Start Main Installer
//
int aroma_start_install(
  CANVAS * bg,
  int cx, int cy, int cw, int ch,
  int px, int py, int pw, int ph,
  CANVAS * cvf, int imgY, int chkFY, int chkFH
);

//
// AROMA Automatic Installation Logging (BOOTMODE=0 & BOOTMODE=1)
//
void         ani_log_sanitize_project(const char * raw, char * out, size_t out_sz);
byte         ani_dir_is_mounted(const char * dir);
void         ani_log_project_name(char * out, size_t out_sz);
void         ani_log_append_session(const char * tag, const char * text);
void         ani_log_append_volkey(const char * line);
byte         ani_log_auto_save(int exit_code, byte config_only);
const char * ani_log_last_path(void);
byte         ani_log_has_install_log(void);
void         ani_log_show_save_dialog(AWINDOWP parent);

//
// AROMA THEME MANAGER
//
void        atheme_releaseall();
void        atheme_release(char * key);
PNGCANVASP  atheme_create(char * key, char * path);
PNGCANVASP  atheme(char * key);
int         atheme_id(char * key);
char    *   atheme_key(int id);
byte        atheme_id_draw(int id, CANVAS * _b, int x, int y, int w, int h);
byte        atheme_draw(char * key, CANVAS * _b, int x, int y, int w, int h);


//
// AROMA Window Management System Functions
//
AWINDOWP  aw(CANVAS * bg);                                  // Create New Window
void      aw_destroy(AWINDOWP win);                         // Destroy Window
void aw_show_ex(AWINDOWP win, byte anitype, int pos, ACONTROLP firstFocus);
void      aw_show(AWINDOWP win);                            // Show Window
void      aw_draw(AWINDOWP win);                            // Redraw Window
void      aw_add(AWINDOWP win, ACONTROLP ctl);              // Add Control into Window
void      aw_post(dword msg);                               // Post Message
dword     aw_dispatch(AWINDOWP win);                        // Dispatch Event, Message & Input
byte      aw_touchoncontrol(ACONTROLP ctl, int x, int y);   // Calculate Touch Position
byte      aw_setfocus(AWINDOWP win, ACONTROLP ctl);         // Set Focus into Control
void      aw_set_on_dialog(byte d);
int       aw_modal_width(int pad, int max_dp);
void      atouch_plaincalibrate();
void      atouch_restorecalibrate();
byte aw_calibtools(AWINDOWP parent);
//
// AROMA Window Dialog Controls
//
void aw_alert(AWINDOWP parent, char * titlev, char * textv, char * img, char * ok_text);
byte aw_confirm(AWINDOWP parent, char * titlev, char * textv, char * img, char * yes_text, char * no_text);
void aw_textdialog(AWINDOWP parent, char * title, char * text, char * ok_text);
void aw_about_dialog(AWINDOWP parent);
byte aui_theme_exists(const char * id);
void aui_set_user_theme(const char * id);
void aui_set_user_theme_nosave(const char * id);
const char * aui_get_user_accent(void);
void aui_set_user_accent(const char * id);
void aui_set_user_accent_nosave(const char * id);
byte aui_font_exists(const char * ttf_file);
const char * aui_get_user_font(void);
void aui_set_user_font(const char * id, const char * ttf_file);
void aui_set_user_font_nosave(const char * id, const char * ttf_file);
const char * aui_get_user_transition(void);
void aui_set_user_transition(const char * style);
void aui_set_user_transition_nosave(const char * style);

/* Persistent Preferences (.aroma-next.conf), Brightness & .anipreset */
void ani_settings_load(void);
void ani_settings_save(void);
byte ani_settings_get_haptics(void);
void ani_settings_set_haptics(byte on);
byte ani_settings_get_sound(void);
void ani_settings_set_sound(byte on);
const char * ani_settings_get_sound_pack(void);
void ani_settings_set_sound_pack(const char * pack);
void ani_settings_set_sound_pack_nosave(const char * pack);
int  ani_settings_get_touch_rot(void);
void ani_settings_set_touch_rot(int deg);
int  ani_settings_cycle_touch_rot(void);
int  ani_settings_get_ui_scale(void);
void ani_settings_set_ui_scale(int pct);
void ani_settings_set_ui_scale_nosave(int pct);
int  ani_settings_get_font_scale(void);
void ani_settings_set_font_scale(int pct);
void ani_settings_set_font_scale_nosave(int pct);
void aui_request_font_refresh(void);
byte ani_brightness_available(void);
int  ani_brightness_get_pct(void);
byte ani_brightness_set_pct(int pct);
byte ani_haptics_available(void);
byte ani_audio_available(void);
byte ani_audio_reprobe_now(void);
void ani_audio_play(const char * spec);
void ani_audio_preview_pack(const char * pack_id);
byte ani_sound_pack_exists(const char * pack_id);
byte ani_net_probe(byte try_bringup, char * iface_out, size_t iface_sz);
const char * ani_net_last_iface(void);
const char * ani_net_last_detail(void);
byte ani_preset_resolve_path(const char * name, char * out_path, size_t out_sz, byte for_write);
int  ani_preset_save(const char * name, char * saved_path, size_t saved_sz);
int  ani_preset_load(const char * name, char * loaded_path, size_t loaded_sz);
int  aui_statusbar_height(void);
void aui_draw_statusbar(CANVAS * cv, int sbH);
void aui_get_slot_suffix(char * out, size_t out_sz);
void aui_set_prop_key(const char * path, const char * key, const char * val);
void aui_sync_theme_and_font(void);
byte afm_is_active(void);
byte afm_run(AWINDOWP parent, const char * start_path);
byte afm_input_dialog_ex(AWINDOWP parent, const char * title, const char * desc,
                         const char * initial, char * out_buf, size_t out_sz, int max_len);
byte aw_showmenu(AWINDOWP parent);

//
// AROMA Window Threading Functions
//
void ac_regbounce(
  ACONTROLP       ctl,
  int      *      scrollY,
  int             maxScrollY
);
void ac_regfling(
  ACONTROLP       ctl,
  AKINETIC    *   akin,
  int      *      scrollY,
  int             maxScrollY
);
void ac_regpushwait(
  ACONTROLP     ctl,
  int     *     moveY,
  int     *     flagpointer,
  int           flagvalue
);
void ac_regscrollto(
  ACONTROLP       ctl,
  int      *      scrollY,
  int             maxScrollY,
  int             requestY,
  int      *      requestHandler,
  int             requestValue
);

//
// AROMA Controls Functions
//
void actext_rebuild(ACONTROLP ctl, int x, int y, int w, int h, char * text, byte isbig, byte toBottom);
void actext_appendtxt(ACONTROLP ctl, char * txt);
ACONTROLP actext(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h,
  char * text,
  byte isbig
);
ACONTROLP acbutton(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h,
  char * text,
  byte isbig,
  byte touchmsg
);
ACONTROLP imgbtn(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h,
  PNGCANVAS * img,
  char * text,
  byte isflat,
  byte touchmsg
);
ACONTROLP imgbtn_reinit(
  AWINDOWP win,
  ACONTROLP ctl,
  int x,
  int y,
  int w,
  int h,
  PNGCANVAS * img,
  char * text,
  byte isflat,
  byte touchmsg
);
ACONTROLP accheck(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h
);
byte accheck_add(ACONTROLP ctl, char * title, char * desc, byte checked);
byte accheck_addgroup(ACONTROLP ctl, char * title, char * desc);
int accheck_itemcount(ACONTROLP ctl);
byte accheck_ischecked(ACONTROLP ctl, int index);
byte accheck_isgroup(ACONTROLP ctl, int index);
int accheck_getgroup(ACONTROLP ctl, int index);
int accheck_getgroupid(ACONTROLP ctl, int index);
ACONTROLP acopt(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h
);
byte acopt_addgroup(ACONTROLP ctl, char * title, char * desc);
byte acopt_add(ACONTROLP ctl, char * title, char * desc, byte selected);
int acopt_getselectedindex(ACONTROLP ctl, int group);
int acopt_getgroupid(ACONTROLP ctl, int index);
ACONTROLP accb(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h,
  char * textv,
  byte checked
);
byte accb_ischecked(ACONTROLP ctl);
ACONTROLP acmenu(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h,
  byte touchmsg
);
byte acmenu_add(ACONTROLP ctl, char * title, char * desc, char * img);
int acmenu_getselectedindex(ACONTROLP ctl);
int acmenu_getscroll(ACONTROLP ctl);
void acmenu_setscroll(ACONTROLP ctl, int y);
void acmenu_set_m3_colors(ACONTROLP ctl, color bg, color card);
void acmenu_set_active_index(ACONTROLP ctl, int idx);
#define aui_is_m3() (strcmp(acfg()->themename, "amoled") == 0)

/* CHECKBOX + OPTIONBOX HYBRID */
ACONTROLP acchkopt(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h
);
byte acchkopt_add(ACONTROLP ctl, char * id, char * title, char * desc, byte checked, byte type);
byte acchkopt_addgroup(ACONTROLP ctl, char * id, char * title, char * desc);
int acchkopt_itemcount(ACONTROLP ctl);
byte acchkopt_ischecked(ACONTROLP ctl, int index);
byte acchkopt_isgroup(ACONTROLP ctl, int index);
int acchkopt_getgroup(ACONTROLP ctl, int index);
int acchkopt_getgroupid(ACONTROLP ctl, int index);
char * acchkopt_getitemiid(ACONTROLP ctl, int index);
int acchkopt_getselectedindex(ACONTROLP ctl, int group);
byte acchkopt_itemtype(ACONTROLP ctl, int index);

/* TOUCH SLIDER CONTROL */
ACONTROLP acslider(
  AWINDOWP win,
  int x, int y, int w, int h,
  int min_val, int max_val, int step, int initial_val,
  const char * unit
);
int  acslider_getvalue(ACONTROLP ctl);
void acslider_setvalue(ACONTROLP ctl, int val);
void acslider_step(ACONTROLP ctl, int delta_steps);

/* ANDROID BOOTMODE=1 SURFACECONTROL + AUDIOTRACK BRIDGE (graph_android.c) */
unsigned char ag_android_is_booted_env(void);
unsigned char ag_android_is_active(void);
unsigned char ag_android_init(int * out_w, int * out_h, int * out_pitch,
                              unsigned char ** out_map, unsigned char * out_shifts);
int  ag_android_vrefresh(void);
unsigned char ag_android_has_tz(void);
int  ag_android_tz_offset_min(void);
void ag_android_flush(void);
unsigned char ag_android_play_pcm(const short * pcm, unsigned int frames,
                                  unsigned int rate, unsigned int channels);
void ag_android_keep_awake(void);
unsigned char ag_android_set_brightness(int pct);
void ag_android_emergency_close(void);
void ag_drm_emergency_close(void);
void a_emergency_resume_ancestors(void);
void ag_android_close(void);

//**********[ AROMA LOGGING ]**********//
#define _AROMA_DEBUG_TAG "aroma"
#ifndef _AROMA_NODEBUG
#define LOGS(...) fprintf(stdout, _AROMA_DEBUG_TAG "/s: " __VA_ARGS__)
#define LOGE(...) fprintf(stdout, _AROMA_DEBUG_TAG "/e: " __VA_ARGS__)
#define LOGW(...) fprintf(stdout, _AROMA_DEBUG_TAG "/w: " __VA_ARGS__)
#define LOGI(...) fprintf(stdout, _AROMA_DEBUG_TAG "/i: " __VA_ARGS__)
#define LOGV(...) fprintf(stdout, _AROMA_DEBUG_TAG "/v: " __VA_ARGS__)
#define LOGD(...) fprintf(stdout, _AROMA_DEBUG_TAG "/d: " __VA_ARGS__)
#else
#define LOGS(...) fprintf(stdout, _AROMA_DEBUG_TAG "/s: " __VA_ARGS__)
#define LOGE(...) fprintf(stdout, _AROMA_DEBUG_TAG "/e: " __VA_ARGS__)
#ifdef _AROMA_VERBOSE_INFO
#define LOGW(...) fprintf(stdout, _AROMA_DEBUG_TAG "/w: " __VA_ARGS__)
#define LOGI(...) fprintf(stdout, _AROMA_DEBUG_TAG "/i: " __VA_ARGS__)
#define LOGV(...) fprintf(stdout, _AROMA_DEBUG_TAG "/v: " __VA_ARGS__)
#define LOGD(...) fprintf(stdout, _AROMA_DEBUG_TAG "/d: " __VA_ARGS__)
#else
#define LOGW(...) /**/
#define LOGI(...) /**/
#define LOGV(...) /**/
#define LOGD(...) /**/
#endif
#endif
#define STRINGIFY(x) #x
#define EXPAND(x) STRINGIFY(x)


#endif // __AROMA_H__
