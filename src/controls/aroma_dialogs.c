/*
 * AROMA-Next UI: Standard Modal Dialogs & Touch Calibration
 */
#include "aroma_controls_internal.h"

int aw_modal_width(int pad, int max_dp) {
  int w = agw() - (pad * 2);
  int ref_dp = ag_get_base_dp();
  if (agdp() > ref_dp) ref_dp = agdp();
  int cap = ref_dp * max_dp;
  if (cap > 0 && w > cap) {
    w = cap;
  }
  return w;
}

/* Tighten vertical sheet metrics proportionally if high DPI or Landscape exceeds screen height */
void aw_clamp_sheet_layout(int item_cnt, int * topPad, int * pad, int * vpad, int * btnH, int * winH) {
  if (*winH <= agh() - (agdp() * 6) || item_cnt <= 0) {
    return;
  }
  *topPad = agdp() * 4;
  *pad    = agdp() * 2;
  *vpad   = max(1, agdp() * 2);
  int avail = agh() - *topPad - *pad - (*vpad * item_cnt) - (agdp() * 6);
  *btnH   = max(avail / item_cnt, ag_fontheight(0) + (agdp() * 3));
  *winH   = *topPad + ((*btnH + *vpad) * item_cnt) + *pad;
  if (*winH > agh() - (agdp() * 2)) {
    *vpad = max(2, *vpad / 2);
    avail = agh() - *topPad - *pad - (*vpad * item_cnt) - (agdp() * 2);
    *btnH = max(avail / item_cnt, ag_fontheight(0) + (agdp() * 2));
    *winH = *topPad + ((*btnH + *vpad) * item_cnt) + *pad;
  }
  if (*winH > agh()) {
    *topPad = max(agdp() * 2, 4);
    *pad    = max(agdp(), 2);
    *vpad   = max(2, agdp() / 2);
    avail   = agh() - *topPad - *pad - (*vpad * item_cnt);
    *btnH   = max(avail / item_cnt, ag_fontheight(0) + 4);
    *winH   = *topPad + ((*btnH + *vpad) * item_cnt) + *pad;
    if (*winH > agh()) *winH = agh();
  }
}

void aw_draw_dialog_border(CANVAS * c, PNGCANVASP winp, int winX, int winY, int winW, int winH, int titH) {
  (void) winp;
  if (aui_is_m3()) {
    return;
  }
  int dlg_id = atheme_id("img.dialog");
  if (dlg_id >= 0 && acfg_var.theme_9p[dlg_id]) {
    return;
  }
  if (acfg_var.border == acfg_var.dialogbg) {
    return;
  }
  int bw = agdp() / 3;
  if (bw < 2) bw = 2;
  int bh = (bw > 2) ? 2 : bw;
  ag_rect(c, winX, winY, winW, bw, acfg_var.border);
  ag_rect(c, winX, winY + winH - bw, winW, bw, acfg_var.border);
  ag_rect(c, winX, winY, bw, winH, acfg_var.border);
  ag_rect(c, winX + winW - bw, winY, bw, winH, acfg_var.border);
  if (titH > bw) {
    ag_rect(c, winX, winY + titH - bh, winW, bh, acfg_var.border);
  }
}

void aw_textdialog(AWINDOWP parent, char * titlev, char * text, char * ok_text) {
  // actext(hWin,txtX,txtY,txtW,txtH,text,0);
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();
  //ag_sync();
  //ag_sync_fade(acfg_var.fadeframes);
  char title[64];
  snprintf(title, 64, "%s", titlev);
  int pad   = agdp() * 4;
  int winW  = aw_modal_width(pad, 210);
  int winX  = (agw() - winW) / 2;
  int txtW  = winW - (pad * 2);
  int txtX  = winX + pad;
  int btnH  = agdp() * 20;
  int titW  = ag_txtwidth(title, 1);
  int titH  = ag_fontheight(1) + (pad * 2);
  PNGCANVASP winp = atheme("img.dialog");
  PNGCANVASP titp = atheme("img.dialog.titlebar");
  APNG9      winv;
  APNG9      titv;
  int vtitY = -1;
  int vpadB = pad;
  int vimgX = winX + pad;
  
  if (titp != NULL) {
    if (apng9_calc(titp, &titv, 1)) {
      int tmptitH = titH - (pad * 2);
      titH        = tmptitH + (titv.t + titv.b);
      vtitY       = titv.t;
    }
  }
  
  if (winp != NULL) {
    if (apng9_calc(winp, &winv, 1)) {
      txtW = winW - (winv.l + winv.r);
      txtX = winX + winv.l;
      vimgX = winX + winv.l;
      vpadB = winv.b;
    }
  }
  
  byte imgE = 0;
  int imgW = 0;
  int imgH = 0;
  int txtH    = agh() / 2;
  int infH    = txtH;
  //-- Calculate Window Size & Position
  int winH    = titH + infH + btnH + (pad * 2) + vpadB;
  int winY    = (agh() / 2) - (winH / 2);
  //-- Calculate Title Size & Position
  int titX    = winX + ((winW - titW) / 2);
  int titY    = winY + pad;
  
  if (vtitY != -1) {
    titY = winY + vtitY;
  }
  
  //-- Calculate Text Size & Position
  int infY    = winY + titH + pad;
  int txtY    = infY;
  //-- Calculate Button Size & Position
  int btnW    = aui_is_m3() ? txtW : (winW / 2);
  int btnY    = infY + infH + pad;
  int btnX    = aui_is_m3() ? txtX : (winX + ((winW - btnW) / 2));
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  
  if (aui_is_m3()) {
    int m3r = agdp() * 10;
    ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, m3r + 1);
    ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, m3r);
    ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg, m3r, 1, 1, 0, 0);
    ag_rect(&alertbg, winX, winY + titH - 1, winW, 1, acfg_var.border);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  else {
    //-- Draw Window
    if (!atheme_draw("img.dialog", &alertbg, winX, winY, winW, winH)) {
      ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
      ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
    }
    
    //-- Draw Title
    if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
      ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
    }
    aw_draw_dialog_border(&alertbg, winp, winX, winY, winW, winH, titH);
    
    ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  AWINDOWP hWin   = aw(&alertbg);
  actext(hWin, txtX, txtY, txtW, txtH, text, 0);
  ACONTROLP okbtn = acbutton(hWin, btnX, btnY, btnW, btnH, (ok_text == NULL ? acfg_var.text_ok : ok_text), 0, 5);
  // aw_show_ex(hWin, 5, 0, okbtn);
  aw_show_ex2(hWin, 5, winX - 1, winY - 1, winW + 2, winH + 2, okbtn);
  /*
  aw_show(hWin);
  aw_setfocus(hWin, okbtn);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 5:
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, winX - 1, winY - 1, winW + 2, winH + 2);
}
void aw_alert(AWINDOWP parent, char * titlev, char * textv, char * img, char * ok_text) {
  if (img) {
    if (strstr(img, "alert") != NULL) ani_audio_play("warn");
    else if (strstr(img, "confirm") != NULL) ani_audio_play("ok");
  }
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();
  //ag_sync();
  //ag_sync_fade(acfg_var.fadeframes);
  char title[96];
  char text[2048];
  snprintf(title, sizeof(title), "%s", titlev);
  snprintf(text, sizeof(text), "%s", textv);
  int pad   = agdp() * 4;
  int winW  = aw_modal_width(pad, 210);
  int winX  = (agw() - winW) / 2;
  int txtW  = winW - (pad * 2);
  int txtX  = winX + pad;
  int btnH  = agdp() * 20;
  int titW  = ag_txtwidth(title, 1);
  int titH  = ag_fontheight(1) + (pad * 2);
  PNGCANVASP winp = atheme("img.dialog");
  PNGCANVASP titp = atheme("img.dialog.titlebar");
  APNG9      winv;
  APNG9      titv;
  int vtitY = -1;
  int vpadB = -1;
  int vimgX = winX + pad;
  
  if (titp != NULL) {
    if (apng9_calc(titp, &titv, 1)) {
      int tmptitH = titH - (pad * 2);
      titH        = tmptitH + (titv.t + titv.b);
      vtitY       = titv.t;
    }
  }
  
  if (winp != NULL) {
    if (apng9_calc(winp, &winv, 1)) {
      txtW = winW - (winv.l + winv.r);
      txtX = winX + winv.l;
      vimgX = winX + winv.l;
      vpadB = winv.b;
    }
  }
  
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE = 0;
  int imgW = 0;
  int imgH = 0;
  
  if (apng_load(&ap, img)) {
    imgE      = 1;
    imgW      = aui_is_m3() ? (agdp() * 22) : min(ap.w, agdp() * 30);
    imgH      = aui_is_m3() ? (agdp() * 22) : min(ap.h, agdp() * 30);
    int imgA  = pad + imgW;
    txtX     += imgA;
    txtW     -= imgA;
  }
  
  int txtH    = ag_txtheight(txtW, text, 0);
  int infH    = ((imgE) && (txtH < imgH)) ? imgH : txtH;
  //-- Calculate Window Size & Position
  int winH    = titH + infH + btnH + (pad * 3);
  
  if (vpadB != -1) {
    winH    = titH + infH + btnH + (pad * 2) + vpadB;
  }
  
  int winY    = (agh() / 2) - (winH / 2);
  //-- Calculate Title Size & Position
  int titX    = winX + ((winW - titW) / 2);
  int titY    = winY + pad;
  
  if (vtitY != -1) {
    titY = winY + vtitY;
  }
  
  //-- Calculate Text Size & Position
  int infY    = winY + titH + pad;
  int txtY    = infY + ((infH - txtH) / 2);
  int imgY    = infY;
  //-- Calculate Button Size & Position
  int btnW    = aui_is_m3() ? (winW - (pad * 2)) : (winW / 2);
  int btnY    = infY + infH + pad;
  int btnX    = aui_is_m3() ? (winX + pad) : (winX + ((winW - btnW) / 2));
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  
  if (aui_is_m3()) {
    int m3r = agdp() * 10;
    ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, m3r + 1);
    ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, m3r);
    ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg, m3r, 1, 1, 0, 0);
    ag_rect(&alertbg, winX, winY + titH - 1, winW, 1, acfg_var.border);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  else {
    //-- Draw Window
    if (!atheme_draw("img.dialog", &alertbg, winX, winY, winW, winH)) {
      ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
      ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
    }
    
    //-- Draw Title
    if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
      ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
    }
    aw_draw_dialog_border(&alertbg, winp, winX, winY, winW, winH, titH);
    
    ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  
  //-- Draw Image
  if (imgE) {
    apng_stretch(&alertbg, &ap, vimgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  if (!aui_is_m3()) {
    ag_textf(&alertbg, txtW, txtX + 1, txtY + 1, text, acfg_var.dialogbg, 0);
  }
  ag_text(&alertbg, txtW, txtX, txtY, text, acfg_var.dialogfg, 0);
  AWINDOWP hWin   = aw(&alertbg);
  ACONTROLP okbtn = acbutton(hWin, btnX, btnY, btnW, btnH, (ok_text == NULL ? acfg_var.text_ok : ok_text), 0, 5);
  // aw_show_ex(hWin, 5, 0, NULL);
  aw_show_ex2(hWin, 5, winX - 1, winY - 1, winW + 2, winH + 2, aui_is_m3() ? okbtn : NULL);
  /*
  aw_show(hWin);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 5:
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, winX - 1, winY - 1, winW + 2, winH + 2);
}
byte aw_confirm(AWINDOWP parent, char * titlev, char * textv, char * img, char * yes_text, char * no_text) {
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();
  //ag_sync();
  //ag_sync_fade(acfg_var.fadeframes);
  char title[96];
  char text[2048];
  snprintf(title, sizeof(title), "%s", titlev);
  snprintf(text, sizeof(text), "%s", textv);
  int pad   = agdp() * 4;
  int winW  = aw_modal_width(pad, 210);
  int winX  = (agw() - winW) / 2;
  int txtW  = winW - (pad * 2);
  int txtX  = winX + pad;
  int btnH  = agdp() * 20;
  int titW  = ag_txtwidth(title, 1);
  int titH  = ag_fontheight(1) + (pad * 2);
  PNGCANVASP winp = atheme("img.dialog");
  PNGCANVASP titp = atheme("img.dialog.titlebar");
  APNG9      winv;
  APNG9      titv;
  int vtitY = -1;
  int vpadB = -1;
  int vimgX = winX + pad;
  
  if (titp != NULL) {
    if (apng9_calc(titp, &titv, 1)) {
      int tmptitH = titH - (pad * 2);
      titH        = tmptitH + (titv.t + titv.b);
      vtitY       = titv.t;
    }
  }
  
  if (winp != NULL) {
    if (apng9_calc(winp, &winv, 1)) {
      txtW = winW - (winv.l + winv.r);
      txtX = winX + winv.l;
      vimgX = winX + winv.l;
      vpadB = winv.b;
    }
  }
  
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE = 0;
  int imgW = 0;
  int imgH = 0;
  
  if (apng_load(&ap, img)) {
    imgE      = 1;
    imgW      = aui_is_m3() ? (agdp() * 22) : min(ap.w, agdp() * 30);
    imgH      = aui_is_m3() ? (agdp() * 22) : min(ap.h, agdp() * 30);
    int imgA  = pad + imgW;
    txtX     += imgA;
    txtW     -= imgA;
  }
  
  int txtH    = ag_txtheight(txtW, text, 0);
  int infH    = ((imgE) && (txtH < imgH)) ? imgH : txtH;
  //-- Calculate Window Size & Position
  int winH    = titH + infH + btnH + (pad * 3);
  
  if (vpadB != -1) {
    winH    = titH + infH + btnH + (pad * 2) + vpadB;
  }
  
  int winY    = (agh() / 2) - (winH / 2);
  //-- Calculate Title Size & Position
  int titX    = winX + ((winW - titW) / 2);
  int titY    = winY + pad;
  
  if (vtitY != -1) {
    titY = winY + vtitY;
  }
  
  //-- Calculate Text Size & Position
  int infY    = winY + titH + pad;
  int txtY    = infY + ((infH - txtH) / 2);
  int imgY    = infY;
  //-- Calculate Button Size & Position
  int btnW    = aui_is_m3() ? ((winW - (pad * 3)) / 2) : ((txtW / 2) - (pad / 2));
  int btnY    = infY + infH + pad;
  int btnX    = aui_is_m3() ? (winX + pad) : txtX;
  int btnX2   = aui_is_m3() ? (btnX + btnW + pad) : (txtX + (txtW / 2) + (pad / 2));
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  
  if (aui_is_m3()) {
    int m3r = agdp() * 10;
    ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, m3r + 1);
    ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, m3r);
    ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg, m3r, 1, 1, 0, 0);
    ag_rect(&alertbg, winX, winY + titH - 1, winW, 1, acfg_var.border);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  else {
    //-- Draw Window
    if (!atheme_draw("img.dialog", &alertbg, winX - 1, winY - 1, winW + 2, winH + 2)) {
      ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
      ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
    }
    
    //-- Draw Title
    if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
      ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
    }
    aw_draw_dialog_border(&alertbg, winp, winX - 1, winY - 1, winW + 2, winH + 2, titH + 1);
    
    ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  
  //-- Draw Image
  if (imgE) {
    apng_stretch(&alertbg, &ap, vimgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  if (!aui_is_m3()) {
    ag_textf(&alertbg, txtW, txtX + 1, txtY + 1, text, acfg_var.dialogbg, 0);
  }
  ag_text(&alertbg, txtW, txtX, txtY, text, acfg_var.dialogfg, 0);
  AWINDOWP hWin   = aw(&alertbg);
  ACONTROLP yesbtn = acbutton(hWin, btnX, btnY, btnW, btnH, (yes_text == NULL ? acfg_var.text_yes : yes_text), 0, 6);
  acbutton(hWin, btnX2, btnY, btnW, btnH, (no_text == NULL ? acfg_var.text_no : no_text), 0, 5);
  //aw_show_ex(hWin, 5, 0, NULL);
  aw_show_ex2(hWin, 5, winX - 1, winY - 1, winW + 2, winH + 2, aui_is_m3() ? yesbtn : NULL);
  byte ondispatch = 1;
  byte res = 0;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6:
        res = 1;
        ondispatch = 0;
        break;
        
      case 5:
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, winX - 1, winY - 1, winW + 2, winH + 2);
  return res;
}
void aw_help_dialog(AWINDOWP parent) {
}
byte aw_calibdraw(CANVAS * c,
                  int id, int * xpos, int * ypos, int * xtch, int * ytch) {
  return 0;
  /*
  ag_draw(agc(), c, 0, 0);
  // usleep(500000);
  int sz = agdp() * 10;
  int ty2 = 0;
  
  if (id == -2) {
    char * txt  =
      "<@center><b>Fine Tuning</b>\n"
      "Use volume button to fine tuning your calibration.\n"
      "Increase if it flicked while hold your finger.\n"
      "Reduce if it sticked while release your finger.\n"
      "<b>NOTE:</b> Smaller value mean more responsive</@>\n\n";
    char * txt2 = "Press Power Key or Other Keys To Continue";
    int txh = ag_txtheight(agw(), txt, 0);
    int tw = ag_txtwidth(txt, 0);
    int tw2 = ag_txtwidth(txt2, 0);
    int tx = (agw() / 2) - (tw / 2);
    int tx2 = (agw() / 2) - (tw2 / 2);
    int ty = (agh() / 2) + (sz * 2);
    ty2 = (ty + ag_fontheight(0) + agdp());
    ty -= txh - ag_fontheight(0);
    ag_text(agc(), agw(), 1, ty + 1, txt, AG_COLOR_BLACK, 0);
    ag_text(agc(), agw(), 0, ty, txt, AG_COLOR_WHITE, 0);
    ag_text(agc(), tw2, tx2 + 1, ty2 + 1, txt2, AG_COLOR_BLACK, 0);
    ag_text(agc(), tw2, tx2, ty2, txt2, AG_COLOR_WHITE, 0);
  }
  else if (id != -1) {
    char txt[128];
    snprintf(txt, 128, "Step %i: Tap The Circle To Calibrate", id + 1);
    char * txt2 = "Press Power Key or Other Keys To Cancel";
    int tw = ag_txtwidth(txt, 0);
    int tw2 = ag_txtwidth(txt2, 0);
    int tx = (agw() / 2) - (tw / 2);
    int tx2 = (agw() / 2) - (tw2 / 2);
    int ty = (agh() / 2) + (sz * 2);
    ty2 = (ty + ag_fontheight(0) + agdp());
    ag_text(agc(), tw, tx + 1, ty + 1, txt, AG_COLOR_BLACK, 0);
    ag_text(agc(), tw, tx, ty, txt, AG_COLOR_WHITE, 0);
    ag_text(agc(), tw2, tx2 + 1, ty2 + 1, txt2, AG_COLOR_BLACK, 0);
    ag_text(agc(), tw2, tx2, ty2, txt2, AG_COLOR_WHITE, 0);
  }
  else {
    char * txt  = "Tap The Screen to Test Calibrated Data";
    char * txt2 = "Press Power or Other Keys To Continue";
    int tw = ag_txtwidth(txt, 0);
    int tw2 = ag_txtwidth(txt2, 0);
    int tx = (agw() / 2) - (tw / 2);
    int tx2 = (agw() / 2) - (tw2 / 2);
    int ty = (agh() / 2) + (sz * 2);
    ty2 = (ty + ag_fontheight(0) + agdp());
    ag_text(agc(), tw, tx + 1, ty + 1, txt, AG_COLOR_BLACK, 0);
    ag_text(agc(), tw, tx, ty, txt, AG_COLOR_WHITE, 0);
    ag_text(agc(), tw2, tx2 + 1, ty2 + 1, txt2, AG_COLOR_BLACK, 0);
    ag_text(agc(), tw2, tx2, ty2, txt2, AG_COLOR_WHITE, 0);
  }
  
  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  ag_sync();
  int rx = 0;
  int ry = 0;
  
  if ((id != -1) && (id != -2)) {
    int x  = xpos[id];
    int y  = ypos[id];
    rx     = x - (sz / 2);
    ry     = y - (sz / 2);
  
    if (id > 0) {
      int prx = xpos[id - 1];
      int pry = ypos[id - 1];
      int px  = prx - (sz / 2);
      int py  = pry - (sz / 2);
      int i;
      int addx = floor((rx - prx) / 10.0);
      int addy = floor((ry - pry) / 10.0);
  
      for (i = 0; i < 9; i++) {
        usleep(5000);
        ag_draw(agc(), &bg, 0, 0);
        prx += addx;
        pry += addy;
        ag_roundgrad(agc(), prx, pry, sz, sz,
                     AG_COLOR_WHITE,
                     ag_rgb(200, 200, 200),
                     sz / 2);
        ag_sync();
      }
  
      usleep(50000);
      ag_draw(agc(), &bg, 0, 0);
    }
  
    ag_roundgrad(
      agc(), rx, ry, sz, sz,
      AG_COLOR_WHITE,
      ag_rgb(200, 200, 200),
      sz / 2);
    ag_sync();
  }
  
  if (id == -2) {
    char txt3[256];
    snprintf(txt3, 256, "<b>Fine Tuning Value : %i</b>", *xpos);
    int ty3 = agh() - (ag_fontheight(0) + (agdp() * 6));
    int tw3 = ag_txtwidth(txt3, 0);
    int tx3 = (agw() / 2) - (tw3 / 2);
    ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
    ag_sync();
  }
  
  byte res = 1;
  byte ond = 1;
  byte onp = 0;
  ui_clear_key_queue();
  
  while (ond) {
    ATEV atev;
    // ui_clear_key_queue();
    int action = atouch_wait_ex(&atev, 1);
  
    switch (action) {
      case ATEV_MOUSEDN: {
          onp = 1;
  
          if ((id == -1) || (id == -2)) {
            ag_draw(agc(), &bg, 0, 0);
            int vz = agdp() * 30;
            int vx = atev.x - (vz / 2);
            int vy = atev.y - (vz / 2);
            char txt3[256];
            snprintf(txt3, 256, "<b>Coordinate: %i x %i</b>", atev.x, atev.y);
            int ty3 = ty2 + ag_fontheight(0) + (agdp() * 6);
            int tw3 = ag_txtwidth(txt3, 0);
            int tx3 = (agw() / 2) - (tw3 / 2);
            ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
            ag_rect(agc(), 0, atev.y, agw(), 1, AG_COLOR_WHITE);
            ag_rect(agc(), atev.x, 0, 1, agh(), AG_COLOR_WHITE);
            ag_roundgrad(agc(), vx, vy, vz, vz, AG_COLOR_WHITE, ag_rgb(180, 180, 180), (vz / 2));
  
            if (id == -2) {
              snprintf(txt3, 256, "<b>Fine Tuning Value : %i</b>", *xpos);
              ty3 = agh() - (ag_fontheight(0) + (agdp() * 6));
              tw3 = ag_txtwidth(txt3, 0);
              tx3 = (agw() / 2) - (tw3 / 2);
              ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
            }
  
            ag_sync();
          }
          else {
            ag_draw(agc(), &bg, 0, 0);
            int agpl = agdp() * 10;
            ag_roundgrad(
              agc(), rx - agpl, ry - agpl, sz + (agpl * 2), sz + (agpl * 2),
              AG_COLOR_WHITE,
              ag_rgb(200, 200, 200),
              (sz / 2) + agpl);
            agpl = agdp() * 7;
            ag_roundgrad(
              agc(), rx - agpl, ry - agpl, sz + (agpl * 2), sz + (agpl * 2),
              ag_rgb(40, 40, 40),
              AG_COLOR_BLACK,
              (sz / 2) + agpl);
            agpl = 0;
            ag_roundgrad(
              agc(), rx - agpl, ry - agpl, sz + (agpl * 2), sz + (agpl * 2),
              AG_COLOR_WHITE,
              ag_rgb(200, 200, 200),
              (sz / 2) + agpl);
            ag_sync();
          }
        }
        break;
  
      case ATEV_MOUSEMV: {
          if (onp) {
            if ((id != -1) && (id != -2)) {
              xtch[id] = atev.x;
              ytch[id] = atev.y;
            }
            else {
              ag_draw(agc(), &bg, 0, 0);
              int vz = agdp() * 30;
              int vx = atev.x - (vz / 2);
              int vy = atev.y - (vz / 2);
              char txt3[256];
              snprintf(txt3, 256, "<b>Coordinate: %i x %i</b>", atev.x, atev.y);
              int ty3 = ty2 + ag_fontheight(0) + (agdp() * 6);
              int tw3 = ag_txtwidth(txt3, 0);
              int tx3 = (agw() / 2) - (tw3 / 2);
              ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
              ag_rect(agc(), 0, atev.y, agw(), 1, AG_COLOR_WHITE);
              ag_rect(agc(), atev.x, 0, 1, agh(), AG_COLOR_WHITE);
              ag_roundgrad(agc(), vx, vy, vz, vz, AG_COLOR_WHITE, ag_rgb(180, 180, 180), (vz / 2));
  
              if (id == -2) {
                snprintf(txt3, 256, "<b>Fine Tuning Value : %i</b>", *xpos);
                ty3 = agh() - (ag_fontheight(0) + (agdp() * 6));
                tw3 = ag_txtwidth(txt3, 0);
                tx3 = (agw() / 2) - (tw3 / 2);
                ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
              }
  
              ag_sync();
            }
          }
        }
        break;
  
      case ATEV_MOUSEUP: {
          if ((id != -1) && (id != -2)) {
            if (onp) {
              if ((xtch[id] > 0) && (ytch[id] > 0)) {
                ond = 0;
              }
  
              onp = 0;
            }
          }
          else {
            ag_draw(agc(), &bg, 0, 0);
            int vz = agdp() * 40;
            int vx = atev.x - (vz / 2);
            int vy = atev.y - (vz / 2);
            char txt3[256];
            snprintf(txt3, 256, "<b>Release Coordinate: %i x %i</b>", atev.x, atev.y);
            int ty3 = ty2 + ag_fontheight(0) + (agdp() * 6);
            int tw3 = ag_txtwidth(txt3, 0);
            int tx3 = (agw() / 2) - (tw3 / 2);
            ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
  
            if (id == -2) {
              snprintf(txt3, 256, "<b>Fine Tuning Value : %i</b>", *xpos);
              ty3 = agh() - (ag_fontheight(0) + (agdp() * 6));
              tw3 = ag_txtwidth(txt3, 0);
              tx3 = (agw() / 2) - (tw3 / 2);
              ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
            }
  
            // ag_roundgrad(agc(),vx,vy,vz,vz,AG_COLOR_WHITE,ag_rgb(180,180,180),(vz/2));
            ag_sync();
          }
        }
        break;
  
      case ATEV_DOWN: {
          if (id == -2) {
            *xpos -= 1;
  
            if (*xpos < 1) {
              *xpos = 1;
            }
  
            atouch_sethack(*xpos);
            ag_draw(agc(), &bg, 0, 0);
            char txt3[256];
            snprintf(txt3, 256, "<b>Fine Tuning Value : %i</b>", *xpos);
            int ty3 = agh() - (ag_fontheight(0) + (agdp() * 6));
            int tw3 = ag_txtwidth(txt3, 0);
            int tx3 = (agw() / 2) - (tw3 / 2);
            ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
            ag_sync();
          }
        }
        break;
  
      case ATEV_UP: {
          if (id == -2) {
            *xpos += 1;
  
            if (*xpos > 100) {
              *xpos = 100;
            }
  
            atouch_sethack(*xpos);
            ag_draw(agc(), &bg, 0, 0);
            char txt3[256];
            snprintf(txt3, 256, "<b>Fine Tuning Value : %i</b>", *xpos);
            int ty3 = agh() - (ag_fontheight(0) + (agdp() * 6));
            int tw3 = ag_txtwidth(txt3, 0);
            int tx3 = (agw() / 2) - (tw3 / 2);
            ag_text(agc(), tw3, tx3, ty3, txt3, AG_COLOR_WHITE, 0);
            ag_sync();
          }
        }
        break;
  
      case ATEV_SELECT:
      case ATEV_BACK:
      case ATEV_MENU: {
          if (atev.d == 0) {
            ond = 0;
            res = 0;
          }
        }
        break;
    }
  }
  
  ag_ccanvas(&bg);
  return res;
  */
}

byte aw_calibmatrix(AW_CALIBPOINTP displayPtr, AW_CALIBPOINTP screenPtr, AW_CALIBMATRIXP matrixPtr) {
  return 0;
  /*
  byte retValue = 1;
  matrixPtr->Divider = ((screenPtr[0].x - screenPtr[2].x) * (screenPtr[1].y - screenPtr[2].y)) -
                       ((screenPtr[1].x - screenPtr[2].x) * (screenPtr[0].y - screenPtr[2].y)) ;
  
  if ( matrixPtr->Divider == 0 ) {
    retValue = 0;
  }
  else {
    matrixPtr->An = ((displayPtr[0].x - displayPtr[2].x) * (screenPtr[1].y - screenPtr[2].y)) -
                    ((displayPtr[1].x - displayPtr[2].x) * (screenPtr[0].y - screenPtr[2].y)) ;
    matrixPtr->Bn = ((screenPtr[0].x - screenPtr[2].x) * (displayPtr[1].x - displayPtr[2].x)) -
                    ((displayPtr[0].x - displayPtr[2].x) * (screenPtr[1].x - screenPtr[2].x)) ;
    matrixPtr->Cn = (screenPtr[2].x * displayPtr[1].x - screenPtr[1].x * displayPtr[2].x) * screenPtr[0].y +
                    (screenPtr[0].x * displayPtr[2].x - screenPtr[2].x * displayPtr[0].x) * screenPtr[1].y +
                    (screenPtr[1].x * displayPtr[0].x - screenPtr[0].x * displayPtr[1].x) * screenPtr[2].y ;
    matrixPtr->Dn = ((displayPtr[0].y - displayPtr[2].y) * (screenPtr[1].y - screenPtr[2].y)) -
                    ((displayPtr[1].y - displayPtr[2].y) * (screenPtr[0].y - screenPtr[2].y)) ;
    matrixPtr->En = ((screenPtr[0].x - screenPtr[2].x) * (displayPtr[1].y - displayPtr[2].y)) -
                    ((displayPtr[0].y - displayPtr[2].y) * (screenPtr[1].x - screenPtr[2].x)) ;
    matrixPtr->Fn = (screenPtr[2].x * displayPtr[1].y - screenPtr[1].x * displayPtr[2].y) * screenPtr[0].y +
                    (screenPtr[0].x * displayPtr[2].y - screenPtr[2].x * displayPtr[0].y) * screenPtr[1].y +
                    (screenPtr[1].x * displayPtr[0].y - screenPtr[0].x * displayPtr[1].y) * screenPtr[2].y ;
  }
  
  return retValue; */
} /* end of setCalibrationMatrix() */

byte aw_calibtools(AWINDOWP parent) {
  aw_alert(parent,
           "No Need Calibration",
           "This version doesn't need any calibration data...",
           NULL,
           NULL);
  return 1;
}
byte aw_calibtools_(AWINDOWP parent) {
  return 0;
  /*
  int USE_HACK = aw_confirm(
                   parent,
                   "Use alternative touch",
                   "Do you want to use alternative touch?\n  Only use if the default method does not work.\n\nPress the volume keys to select Yes or No.",
                   "@alert",
                   acfg_var.text_no,
                   acfg_var.text_yes
                 );
  int current_hack = atouch_gethack();
  int new_hack_val = 0;
  
  if (!USE_HACK) {
    atouch_sethack(20);
    new_hack_val = 20;
  }
  else {
    atouch_sethack(0);
  }
  
  //-- Set Mask
  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 1;
  ag_rectopa(agc(), 0, 0, agw(), agh(), AG_COLOR_BLACK, 220);
  ag_sync();
  byte isvalid = 0;
  //-- Initializing Canvas
  CANVAS ccv;
  ag_canvas(&ccv, agw(), agh());
  ag_blur(&ccv, agc(), agdp() * 2);
  atouch_plaincalibrate();
  int dp10    = agdp() * 20;
  int xpos[3] = {
    dp10, agw() - dp10, agw() / 2
  };
  int ypos[3] = {
    dp10, agh() / 2, agh() - dp10
  };
  int xtch[3] = { 0, 0, 0 };
  int ytch[3] = { 0, 0, 0 };
  AW_CALIBPOINT dPoint[3];
  AW_CALIBPOINT tPoint[3];
  int i;
  
  for (i = 0; i < 3; i++) {
    if (!aw_calibdraw(&ccv, i, xpos, ypos, xtch, ytch)) {
      goto doneit;
    }
  
    dPoint[i].x = ((float) xpos[i]) / 2;
    dPoint[i].y = ((float) ypos[i]) / 2;
    tPoint[i].x = ((float) xtch[i]) / 2;
    tPoint[i].y = ((float) ytch[i]) / 2;
  }
  
  AW_CALIBMATRIX matrix;
  
  if (aw_calibmatrix(dPoint, tPoint, &matrix)) {
    atouch_matrix_calibrate(&matrix);
  
    if (new_hack_val) {
      aw_calibdraw(&ccv, -2, &new_hack_val, ypos, xtch, ytch);
    }
    else {
      aw_calibdraw(&ccv, -1, xpos, ypos, xtch, ytch);
    }
  
    isvalid       = 1;
  }
  else {
    aw_alert(parent,
             "Calibrated Data",
             "Calibrated data not valid, please try again...",
             "@alert",
             NULL);
  }
  
  doneit:
  ag_ccanvas(&ccv);
  on_dialog_window = 0;
  aw_unmuteparent(parent, tmpc);
  byte dont_restore_caldata = 0;
  
  if (isvalid) {
    char data_calib[256];
    char datax[256];
    snprintf(datax, 256,
             "calibrate_matrix(\n"
             " \"%01.2f\",\"%01.2f\",\"%01.2f\",\"%01.2f\",\n"
             " \"%01.2f\",\"%01.2f\",\"%01.2f\",\"%i\"\n"
             ");",
             matrix.An, matrix.Bn, matrix.Cn,
             matrix.Dn, matrix.En, matrix.Fn,
             matrix.Divider, new_hack_val);
    snprintf(data_calib, 256,
             "Use/replace this command in <#009>aroma-config</#>:\n\n"
             "<#060>%s</#>\n\nLook at Recovery Log to copy this values.", datax);
    printf("\n\n\nCALIBRATION DATA\n================\nUse/replace this command in aroma-config\n%s\n\n\n",
           datax);
    aw_alert(parent,
             "Calibrated Data",
             data_calib,
             "@info",
             NULL);
    char msg_calib[256];
    snprintf(msg_calib, 256, "Do you want to use the current calibrated data in the current process?");
    dont_restore_caldata = aw_confirm(
                             parent,
                             "Calibration Data",
                             msg_calib,
                             "@info",
                             NULL,
                             NULL
                           );
  }
  
  if (!dont_restore_caldata) {
    atouch_sethack(current_hack);
    atouch_restorecalibrate();
  }
  
  return isvalid;*/
}
