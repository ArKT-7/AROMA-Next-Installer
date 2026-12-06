#ifndef __AROMA_CONTROLS_INTERNAL_H__
#define __AROMA_CONTROLS_INTERNAL_H__

#include <sched.h>
#include <time.h>
#include "../aroma.h"

extern AC_CONFIG acfg_var;
extern byte      on_dialog_window;
extern byte      aw_reopen_appearance;

/* aroma_controls.c */
CANVAS * aw_muteparent(AWINDOWP win);
CANVAS * aw_maskparent(void);
void     aw_unmuteparent(AWINDOWP win, CANVAS * p);
void     aw_unmaskparent(AWINDOWP win, CANVAS * p, CANVAS * maskc, int x, int y, int w, int h);
void     aw_redraw_ex(AWINDOWP win, byte syncnow);
void     aw_redraw(AWINDOWP win);
void     aw_show_ex2(AWINDOWP win, byte anitype, int x, int pos, int w, int h, ACONTROLP firstFocus);

/* aroma_dialogs.c */
void aw_clamp_sheet_layout(int item_cnt, int * topPad, int * pad, int * vpad, int * btnH, int * winH);
void aw_draw_dialog_border(CANVAS * c, PNGCANVASP winp, int winX, int winY, int winW, int winH, int titH);
void aw_help_dialog(AWINDOWP parent);
byte aw_calibtools_(AWINDOWP parent);

/* aroma_appearance_ui.c */
void aw_draw_bottom_sheet_bg(CANVAS * cv, int winX, int winY, int winW, int winH);
byte aw_themes_submenu(AWINDOWP parent);

#endif
