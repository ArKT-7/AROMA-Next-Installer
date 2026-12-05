/*
 * AROMA-Next UI: Interactive Edify Wizard Pages & Dialogs
 */
#include "aui_internal.h"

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
