#ifndef __AROMA_CONTROLS_INTERNAL_H__
#define __AROMA_CONTROLS_INTERNAL_H__

#include <sched.h>
#include <time.h>
#include "../aroma.h"

extern AC_CONFIG acfg_var;
extern byte      on_dialog_window;
extern byte      aw_reopen_appearance;

void aw_clamp_sheet_layout(int item_cnt, int * topPad, int * pad, int * vpad, int * btnH, int * winH);
void aw_draw_dialog_border(CANVAS * c, PNGCANVASP winp, int winX, int winY, int winW, int winH, int titH);
void aw_draw_bottom_sheet_bg(CANVAS * cv, int winX, int winY, int winW, int winH);
byte aw_themes_submenu(AWINDOWP parent);

#endif
