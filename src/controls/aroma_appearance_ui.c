/*
 * AROMA-Next UI: Live Appearance Hub, Pickers & Bottom Sheets
 */
#include "aroma_controls_internal.h"

static const char * aw_theme_display_name(const char * id) {
  if (!id || id[0] == '\0' || strcmp(id, "generic") == 0) return "Generic";
  if (strcmp(id, "amoled") == 0)      return "AMOLED Modern";
  if (strcmp(id, "blacknwhite") == 0) return "Black & White";
  if (strcmp(id, "ics") == 0)         return "ICS Theme";
  if (strcmp(id, "miui4") == 0)       return "MIUI 4 Theme";
  if (strcmp(id, "miui") == 0)        return "MIUI Theme";
  if (strcmp(id, "touchwiz") == 0)    return "TouchWiz";
  if (strcmp(id, "franzyroy") == 0)   return "Franzyroy";
  return id;
}

static const char * aw_accent_display_name(const char * id) {
  if (!id || id[0] == '\0' || strcmp(id, "default") == 0) return "Theme Default";
  if (strcmp(id, "blue") == 0)    return "Pixel Blue";
  if (strcmp(id, "mono") == 0)    return "Monochrome White";
  if (strcmp(id, "emerald") == 0) return "Emerald Green";
  if (strcmp(id, "crimson") == 0) return "Crimson Red";
  if (strcmp(id, "amber") == 0)   return "Warm Amber";
  if (strcmp(id, "violet") == 0)  return "Electric Violet";
  if (strcmp(id, "cyan") == 0)    return "Ice Cyan";
  return id;
}

static const char * aw_font_display_name(const char * id) {
  if (!id || id[0] == '\0')                return "Google Sans";
  if (strcmp(id, "googlesans") == 0)       return "Google Sans";
  if (strcmp(id, "roboto") == 0)           return "Roboto";
  if (strcmp(id, "inter") == 0)            return "Inter";
  if (strcmp(id, "plusjakartasans") == 0)  return "Plus Jakarta Sans";
  if (strcmp(id, "outfit") == 0)           return "Outfit";
  if (strcmp(id, "ubuntu") == 0)           return "Ubuntu";
  if (strcmp(id, "jetbrainsmono") == 0)    return "JetBrains Mono";
  return id;
}

static const char * aw_transition_display_name(const char * id) {
  if (!id || id[0] == '\0')        return "Fade";
  if (strcmp(id, "fade") == 0)     return "Fade";
  if (strcmp(id, "slide") == 0)    return "Slide";
  if (strcmp(id, "stack") == 0)    return "Stack";
  if (strcmp(id, "zoom") == 0)     return "Zoom";
  if (strcmp(id, "none") == 0)     return "None (Instant)";
  return id;
}

void aw_about_dialog(AWINDOWP parent) {
  char unchkmsg[2048];
  char slot[16] = {0};
  aui_get_slot_suffix(slot, sizeof(slot));
  const char * backend_str = (ag_backend() == 2) ? "DRM/KMS" : ((ag_backend() == 1) ? "fbdev" : "Headless");

  snprintf(unchkmsg, sizeof(unchkmsg),
           "<b>%s %s</b>\n"
           "%s\n\n"
           "<b>Build:</b> <#selectbg_g>%s</#> (%s)\n"
           "<b>Origin:</b> %s\n"
           "<b>Support:</b> %s\n"
           "<u>%s</u>\n\n"
           "<b>Display:</b> %s  •  %dx%d (dp=%d)%s%s\n"
           "<b>Appearance:</b> %s  •  %s  •  %s\n\n"
           "<b>Package Name:</b>  <#selectbg_g>%s</#>\n"
           "<b>Version:</b>  <#selectbg_g>%s</#>\n"
           "<b>Author:</b>  <#selectbg_g>%s</#>\n"
           "<b>Device:</b>  <#selectbg_g>%s</#>\n"
           "<b>Date / Update:</b>  <#selectbg_g>%s</#>",
           AROMA_NAME,
           AROMA_VERSION,
           AROMA_COPY,
           AROMA_BUILD,
           AROMA_BUILD_CN,
           AROMA_BUILD_L,
           AROMA_BUILD_A,
           AROMA_BUILD_URL,
           backend_str, agw(), agh(), agdp(),
           slot[0] ? "  •  Slot " : "",
           slot[0] ? ((strcmp(slot, "_a") == 0) ? "A" : ((strcmp(slot, "_b") == 0) ? "B" : slot)) : "",
           aw_theme_display_name(acfg()->themename),
           aw_accent_display_name(aui_get_user_accent()),
           aw_font_display_name(aui_get_user_font()),
           acfg()->rom_name,
           acfg()->rom_version,
           acfg()->rom_author,
           acfg()->rom_device,
           acfg()->rom_date
          );
  aw_alert(parent,
           AROMA_NAME " " AROMA_VERSION,
           unchkmsg,
           "@info",
           NULL);
}

/* Stay-Open Live Preview Picker Dialog:
 * Tapping any item applies it LIVE & redraws the dialog in-place without closing,
 * preserving scroll position so the user can browse & try every option freely!
 * Only tapping "Done" closes the picker. Returns 1 if any change was applied. */
typedef void (*AW_LIVE_APPLY_FN)(int pick_idx, void * ctx);


static byte aw_live_picker_loop(
  AWINDOWP parent,
  const char * title_str,
  const char ** titles,
  const char ** descs,
  int count,
  int active_idx,
  int height_pct,
  AW_LIVE_APPLY_FN apply_fn,
  void * ctx
) {
  if (count <= 0) {
    return 0;
  }

  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();

  int saved_scroll = 0;
  byte any_applied = 0;
  byte first_show = 1;
  byte stay_open = 1;
  int last_winX = 0, last_winY = 0, last_winW = agw(), last_winH = agh();

  while (stay_open) {
    char title[64];
    snprintf(title, sizeof(title), "%s", title_str);
    int titW = ag_txtwidth(title, 1);
    int btnH = agdp() * 20;

    CANVAS alertbg;
    ag_canvas(&alertbg, agw(), agh());
    ag_draw(&alertbg, maskc, 0, 0);

    int listX, listY, listW, listH, btnX, btnY, btnW;

    if (aui_is_m3()) {
      /* Unified Material 3 Tall Modal Bottom Sheet (matches 3-dot & Appearance hub 1:1!) */
      int pad    = agdp() * 5;
      int topPad = agdp() * 10;
      int titH   = ag_fontheight(1) + (agdp() * 5);
      int maxLH  = agh() - aui_statusbar_height() - topPad - titH - btnH - (pad * 3) - (agdp() * 16);
      listH      = (agh() * height_pct) / 100;
      if (listH > maxLH && maxLH > agdp() * 40) listH = maxLH;

      int winW = aw_modal_width(0, 240);
      int winH = topPad + titH + listH + pad + btnH + pad;
      int winX = (agw() - winW) / 2;
      int winY = agh() - winH;
      last_winX = winX; last_winY = winY; last_winW = winW; last_winH = winH;

      aw_draw_bottom_sheet_bg(&alertbg, winX, winY, winW, winH);
      ag_text(&alertbg, titW + (agdp() * 2), winX + ((winW - titW) / 2), winY + topPad, title, acfg_var.dlgtitlefg, 1);

      /* Align acmenu cards pixel-for-pixel with Done button (compensating acmenu's internal agdp()*4 margin) */
      int m3_inset = pad - (agdp() * 4);
      if (m3_inset < 0) m3_inset = 0;
      listX = winX + m3_inset;
      listW = winW - (m3_inset * 2);
      listY = winY + topPad + titH;
      btnX  = winX + pad;
      btnW  = winW - (pad * 2);
      btnY  = listY + listH + pad;
    }
    else {
      int pad  = agdp() * 4;
      int winW = aw_modal_width(pad, 210);
      int winX = (agw() - winW) / 2;
      int titH = ag_fontheight(1) + (pad * 2);

      PNGCANVASP winp = atheme("img.dialog");
      PNGCANVASP titp = atheme("img.dialog.titlebar");
      APNG9 winv, titv;
      int vtitY = -1;
      int vpadB = pad;
      listX = winX + pad;
      listW = winW - (pad * 2);
      int tit_id = atheme_id("img.dialog.titlebar");
      int dlg_id = atheme_id("img.dialog");

      if (titp != NULL && tit_id >= 0 && acfg_var.theme_9p[tit_id] && apng9_calc(titp, &titv, 1)) {
        int tmptitH = titH - (pad * 2);
        titH  = tmptitH + (titv.t + titv.b);
        vtitY = titv.t;
      }
      if (winp != NULL && dlg_id >= 0 && acfg_var.theme_9p[dlg_id] && apng9_calc(winp, &winv, 1)) {
        listW = winW - (winv.l + winv.r);
        listX = winX + winv.l;
        vpadB = winv.b;
      }

      listH = (agh() * height_pct) / 100;
      int winH  = titH + listH + btnH + (pad * 2) + vpadB;
      int winY  = (agh() / 2) - (winH / 2);
      int titX  = winX + ((winW - titW) / 2);
      int titY  = (vtitY != -1) ? (winY + vtitY) : (winY + pad);
      listY = winY + titH + pad;
      btnX  = listX;
      btnW  = listW;
      btnY  = listY + listH + pad;
      last_winX = winX; last_winY = winY; last_winW = winW; last_winH = winH;

      if (!atheme_draw("img.dialog", &alertbg, winX, winY, winW, winH)) {
        ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
        ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
      }
      if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
        ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
      }
      aw_draw_dialog_border(&alertbg, winp, winX, winY, winW, winH, titH);
      ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
      ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
    }

    AWINDOWP hWin = aw(&alertbg);
    ACONTROLP menu1 = acmenu(hWin, listX, listY, listW, listH, 6);
    if (aui_is_m3()) {
      acmenu_set_m3_colors(menu1, acfg_var.dialogbg, acfg_var.controlbg);
    }
    int i;
    for (i = 0; i < count; i++) {
      char tbuf[128];
      if (i == active_idx) {
        snprintf(tbuf, sizeof(tbuf), "<b>%s  • Active</b>", titles[i]);
      }
      else {
        snprintf(tbuf, sizeof(tbuf), "%s", titles[i]);
      }
      acmenu_add(menu1, tbuf, (char *) descs[i], "");
    }
    acmenu_set_active_index(menu1, active_idx);
    acmenu_setscroll(menu1, saved_scroll);
    ACONTROLP donebtn = acbutton(hWin, btnX, btnY, btnW, btnH, "Done", 0, 5);
    aw_show_ex2(hWin, first_show ? 5 : 4, 0, 0, agw(), agh(), donebtn);
    first_show = 0;

    byte ondispatch = 1;
    while (ondispatch) {
      dword msg = aw_dispatch(hWin);
      switch (aw_gm(msg)) {
        case 6: {
          int sel = acmenu_getselectedindex(menu1);
          saved_scroll = acmenu_getscroll(menu1);
          if (sel >= 0 && sel < count) {
            active_idx = sel;
            if (apply_fn) {
              apply_fn(sel, ctx);
              aui_sync_theme_and_font();
              any_applied = 1;
            }
          }
          ondispatch = 0; /* Rebuild dialog immediately with new live look! */
        } break;
        case 5:
          stay_open = 0;
          ondispatch = 0;
          break;
      }
    }

    aw_destroy(hWin);
    ag_ccanvas(&alertbg);
  }

  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, 0, 0, agw(), agh());
  return any_applied;
}

static void aw_apply_theme_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  aui_set_user_theme(ids[pick]);
}

static byte aw_theme_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } known_themes[] = {
    { "amoled",      "AMOLED Modern", "Pure OLED Black & Material 3 You Surfaces" },
    { "blacknwhite", "Black & White", "High-Contrast Monochrome by Miustone" },
    { "ics",         "ICS Theme",     "Ice Cream Sandwich by DemonWav & amarullz" },
    { "miui4",       "MIUI 4 Theme",  "MIUI 4/ICS by amarullz & Lennox" },
    { "miui",        "MIUI Theme",    "Classic MIUI by mickey-r & amarullz" },
    { "touchwiz",    "TouchWiz",      "TouchWiz by titanic_fanatic" },
    { "franzyroy",   "Franzyroy",     "Franzyroy by franzyroy" },
    { "",            "Generic",       "Unthemed Classic AROMA" }
  };

  const char * avail_ids[10];
  const char * avail_titles[10];
  const char * avail_descs[10];
  int avail_cnt = 0;
  int active_idx = -1;
  int i;
  for (i = 0; i < (int)(sizeof(known_themes) / sizeof(known_themes[0])); i++) {
    if (aui_theme_exists(known_themes[i].id)) {
      if (strcmp(acfg_var.themename, known_themes[i].id) == 0) {
        active_idx = avail_cnt;
      }
      avail_ids[avail_cnt]    = known_themes[i].id;
      avail_titles[avail_cnt] = known_themes[i].title;
      avail_descs[avail_cnt]  = known_themes[i].desc;
      avail_cnt++;
    }
  }
  return aw_live_picker_loop(parent, "Themes (Live Preview)", avail_titles, avail_descs, avail_cnt, active_idx, 58, aw_apply_theme_cb, (void *) avail_ids);
}

static void aw_apply_accent_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  aui_set_user_accent(ids[pick]);
}

static byte aw_accent_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } accents[] = {
    { "default", "Theme Default",    "Use the active theme's native highlight colors" },
    { "blue",    "Pixel Blue",       "#3B82F6 — Modern Material You Blue" },
    { "mono",    "Monochrome White", "#EAEAEA — Crisp High-Contrast Silver/White" },
    { "emerald", "Emerald Green",    "#10B981 — Vibrant Material Emerald" },
    { "crimson", "Crimson Red",      "#EF4444 — Bold Red Accent" },
    { "amber",   "Warm Amber",       "#F59E0B — Golden Amber Highlight" },
    { "violet",  "Electric Violet",  "#8B5CF6 — Deep Material You Purple" },
    { "cyan",    "Ice Cyan",         "#06B6D4 — Cool Cyan Highlight" }
  };
  int cnt = (int)(sizeof(accents) / sizeof(accents[0]));
  const char * ids[10];
  const char * titles[10];
  const char * descs[10];
  const char * cur = aui_get_user_accent();
  int active_idx = 0;
  int i;
  for (i = 0; i < cnt; i++) {
    ids[i]    = accents[i].id;
    titles[i] = accents[i].title;
    descs[i]  = accents[i].desc;
    if (cur && strcmp(cur, accents[i].id) == 0) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "Accent Color (Live Preview)", titles, descs, cnt, active_idx, 58, aw_apply_accent_cb, (void *) ids);
}

typedef struct {
  const char ** ids;
  const char ** files;
} AW_FONT_CTX;

static void aw_apply_font_cb(int pick, void * ctx) {
  AW_FONT_CTX * fc = (AW_FONT_CTX *) ctx;
  aui_set_user_font(fc->ids[pick], fc->files[pick]);
}

static byte aw_font_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * file;
    const char * title;
    const char * desc;
  } known_fonts[] = {
    { "googlesans",      "GoogleSans-Regular.ttf",      "Google Sans",       "Modern Sans by Google (Default)" },
    { "roboto",          "Roboto-Regular.ttf",          "Roboto",            "Classic Android System Font" },
    { "inter",           "Inter-Regular.ttf",           "Inter",             "Clean High-Legibility UI Font" },
    { "plusjakartasans", "PlusJakartaSans-Regular.ttf", "Plus Jakarta Sans", "Geometric Modern Display Sans" },
    { "outfit",          "Outfit-Regular.ttf",          "Outfit",            "Minimalist Geometric Sans" },
    { "ubuntu",          "Ubuntu-Regular.ttf",          "Ubuntu",            "Humanist Sans by Canonical" },
    { "jetbrainsmono",   "JetBrainsMono-Regular.ttf",   "JetBrains Mono",    "Developer Monospace Font" }
  };

  const char * avail_ids[8];
  const char * avail_files[8];
  const char * avail_titles[8];
  const char * avail_descs[8];
  int avail_cnt = 0;
  int active_idx = -1;
  const char * cur_font = aui_get_user_font();
  int i;
  for (i = 0; i < (int)(sizeof(known_fonts) / sizeof(known_fonts[0])); i++) {
    if (aui_font_exists(known_fonts[i].file)) {
      if (cur_font && strcmp(cur_font, known_fonts[i].id) == 0) {
        active_idx = avail_cnt;
      }
      avail_ids[avail_cnt]    = known_fonts[i].id;
      avail_files[avail_cnt]  = known_fonts[i].file;
      avail_titles[avail_cnt] = known_fonts[i].title;
      avail_descs[avail_cnt]  = known_fonts[i].desc;
      avail_cnt++;
    }
  }
  AW_FONT_CTX fctx = { avail_ids, avail_files };
  return aw_live_picker_loop(parent, "Fonts (Live Preview)", avail_titles, avail_descs, avail_cnt, active_idx, 56, aw_apply_font_cb, &fctx);
}

static void aw_apply_ui_scale_cb(int pick, void * ctx) {
  const int * pcts = (const int *) ctx;
  ani_settings_set_ui_scale(pcts[pick]);
}

static byte aw_ui_scale_dialog(AWINDOWP parent) {
  static const struct {
    int pct;
    const char * name;
    const char * note;
  } presets[] = {
    { 75,  "Compact (75%)",      "Denser layout with extra screen space" },
    { 85,  "Small (85%)",        "Slightly smaller controls and spacing" },
    { 100, "Balanced (Default)", "Auto-tuned for your display" },
    { 118, "Large (118%)",       "Comfortable larger buttons and padding" },
    { 135, "Extra Large (135%)", "Big high-legibility layout" },
    { 160, "Max (160%)",         "Classic oversized tablet/phone scaling" }
  };
  int cnt = (int)(sizeof(presets) / sizeof(presets[0]));
  int pcts[8];
  char tbufs[8][64];
  char dbufs[8][96];
  const char * titles[8];
  const char * descs[8];
  int cur = ani_settings_get_ui_scale();
  int active_idx = 2;
  int i;
  for (i = 0; i < cnt; i++) {
    pcts[i] = presets[i].pct;
    snprintf(tbufs[i], sizeof(tbufs[i]), "%s", presets[i].name);
    snprintf(dbufs[i], sizeof(dbufs[i]), "%s (%ddp)", presets[i].note, ag_calc_scaled_dp(presets[i].pct));
    titles[i] = tbufs[i];
    descs[i]  = dbufs[i];
    if (cur == presets[i].pct) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "UI Scale / DPI (Live)", titles, descs, cnt, active_idx, 52, aw_apply_ui_scale_cb, (void *) pcts);
}

static void aw_apply_font_scale_cb(int pick, void * ctx) {
  const int * pcts = (const int *) ctx;
  ani_settings_set_font_scale(pcts[pick]);
}

static byte aw_font_scale_dialog(AWINDOWP parent) {
  static const struct {
    int pct;
    const char * title;
    const char * desc;
  } presets[] = {
    { 80,  "Compact (80%)",           "Smaller dense text for maximum content" },
    { 90,  "Small (90%)",             "Slightly tighter body & header text" },
    { 100, "Balanced (Default 100%)", "Recommended default font sizing" },
    { 112, "Large (112%)",            "Slightly larger comfortable reading" },
    { 125, "Extra Large (125%)",      "High-visibility larger text" },
    { 140, "Huge (140%)",             "Maximum accessibility text size" }
  };
  int cnt = (int)(sizeof(presets) / sizeof(presets[0]));
  int pcts[8];
  const char * titles[8];
  const char * descs[8];
  int cur = ani_settings_get_font_scale();
  int active_idx = 2;
  int i;
  for (i = 0; i < cnt; i++) {
    pcts[i]   = presets[i].pct;
    titles[i] = presets[i].title;
    descs[i]  = presets[i].desc;
    if (cur == presets[i].pct) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "Font Size (Live)", titles, descs, cnt, active_idx, 52, aw_apply_font_scale_cb, (void *) pcts);
}

static void aw_apply_transition_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  aui_set_user_transition(ids[pick]);
}

static byte aw_transition_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } styles[] = {
    { "fade",  "Fade",           "Ultra-clean 60-120Hz smooth crossfade (Default)" },
    { "slide", "Slide",          "Classic smooth horizontal slide" },
    { "stack", "Stack",          "Depth card stack with scale & overlay" },
    { "zoom",  "Zoom",           "Modern Material-style zoom & fade transition" },
    { "none",  "None (Instant)", "Disable animations for instant screen switching" }
  };
  int cnt = (int)(sizeof(styles) / sizeof(styles[0]));
  const char * ids[8];
  const char * titles[8];
  const char * descs[8];
  const char * cur_tr = aui_get_user_transition();
  int active_idx = 0;
  int i;
  for (i = 0; i < cnt; i++) {
    ids[i]    = styles[i].id;
    titles[i] = styles[i].title;
    descs[i]  = styles[i].desc;
    if (cur_tr && strcmp(cur_tr, styles[i].id) == 0) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "Transitions (Live)", titles, descs, cnt, active_idx, 48, aw_apply_transition_cb, (void *) ids);
}

static const char * aw_sound_pack_display_name(void) {
  if (!ani_settings_get_sound()) return "Silent (Off)";
  const char * id = ani_settings_get_sound_pack();
  if (!id || strcmp(id, "ani") == 0)    return "AROMA-Next";
  if (strcmp(id, "google") == 0)        return "Google Pixel";
  if (strcmp(id, "miui") == 0)          return "MIUI Nature";
  if (strcmp(id, "razer") == 0)         return "Razer Gaming";
  if (strcmp(id, "retro") == 0)         return "Console Retro";
  return id;
}

static void aw_apply_sound_pack_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  ani_settings_set_sound_pack(ids[pick]);
  if (strcmp(ids[pick], "silent") != 0) {
    ani_audio_reprobe_now();
    ani_audio_preview_pack(ids[pick]);
  }
}

static byte aw_sound_pack_dialog(AWINDOWP parent) {
  byte audio_ok = ani_audio_reprobe_now();
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } packs[] = {
    { "ani",    "AROMA-Next Signature", "Original glass-marimba & warm Material You tones" },
    { "google", "Google Pixel",         "Crisp Material You Pixel system UI sounds" },
    { "miui",   "MIUI Nature",          "Organic water-drop & marimba MIUI UI sounds" },
    { "razer",  "Razer Gaming",         "Sleek metallic & tactile Razer Phone UI sounds" },
    { "retro",  "Console Retro",        "Cozy handheld & console menu chimes" },
    { "silent", "Silent (Off)",         "Mute all UI sounds" }
  };

  const char * avail_ids[8];
  const char * avail_titles[8];
  const char * avail_descs[8];
  int cnt = 0;
  int active_idx = 0;
  const char * cur = ani_settings_get_sound() ? ani_settings_get_sound_pack() : "silent";
  int i;
  for (i = 0; i < (int)(sizeof(packs) / sizeof(packs[0])); i++) {
    if (strcmp(packs[i].id, "ani") != 0 && strcmp(packs[i].id, "silent") != 0 &&
        !ani_sound_pack_exists(packs[i].id)) {
      continue;
    }
    if (cur && strcmp(cur, packs[i].id) == 0) {
      active_idx = cnt;
    }
    avail_ids[cnt]    = packs[i].id;
    avail_titles[cnt] = packs[i].title;
    avail_descs[cnt]  = packs[i].desc;
    cnt++;
  }
  const char * hdr = audio_ok ? "Sound Pack (Tap to Preview)"
                              : "Sound Pack (Plug USB-C Audio / No Card)";
  return aw_live_picker_loop(parent, hdr, avail_titles, avail_descs, cnt, active_idx, 52, aw_apply_sound_pack_cb, (void *) avail_ids);
}

void aw_draw_bottom_sheet_bg(CANVAS * cv, int winX, int winY, int winW, int winH) {
  if (aui_is_m3()) {
    int r = agdp() * 10;
    int bx = (winX > 0) ? (winX - 1) : winX;
    int bw = (winX > 0) ? (winW + 2) : winW;
    ag_roundgrad_ex(cv, bx, winY - 1, bw, winH + 1, acfg_var.border, acfg_var.border, r, 1, 1, 0, 0);
    ag_roundgrad_ex(cv, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, r, 1, 1, 0, 0);
    /* Material 3 centered drag-handle pill */
    int hw = agdp() * 24;
    int hh = max(agdp() * 2, 4);
    int hx = winX + ((winW - hw) / 2);
    int hy = winY + (agdp() * 4);
    ag_roundgrad(cv, hx, hy, hw, hh, acfg_var.border, acfg_var.border, hh / 2);
  }
  else {
    ag_roundgrad_ex(cv, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, 0, 1, 1, 0, 0);
    ag_roundgrad_ex(cv, winX, winY, winW, winH, acfg_var.navbg, acfg_var.navbg_g, 0, 1, 1, 0, 0);
  }
}

static void aw_brightness_dialog(AWINDOWP parent) {
  if (!ani_brightness_available()) return;

  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 2;
  ag_rectopa(agc(), 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);

  int pad    = agdp() * 5;
  int winW   = aw_modal_width(pad, 210);
  int titH   = ag_fontheight(1) + (pad * 2);
  int cardH  = ag_fontheight(1) + ag_fontheight(0) + (agdp() * 34);
  int btnH   = agdp() * 20;
  int winH   = titH + cardH + (btnH * 2) + (pad * 5);
  if (winH > agh() - (pad * 2)) {
    pad   = agdp() * 3;
    titH  = ag_fontheight(1) + (pad * 2);
    cardH = ag_fontheight(1) + ag_fontheight(0) + (agdp() * 24);
    btnH  = agdp() * 16;
    winH  = titH + cardH + (btnH * 2) + (pad * 5);
  }
  int winX   = (agw() - winW) / 2;
  int winY   = (agh() - winH) / 2;
  int inX    = winX + pad;
  int inW    = winW - (pad * 2);

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  aw_draw_bottom_sheet_bg(&bg, winX, winY, winW, winH);
  ag_text(&bg, inW, inX, winY + pad, "Screen Brightness (5% min)", acfg_var.dialogfg, 1);

  int cur_pct = ani_brightness_get_pct();
  AWINDOWP hWin = aw(&bg);
  int sldY = winY + titH + pad;
  ACONTROLP sld = acslider(hWin, inX, sldY, inW, cardH, 5, 100, 5, cur_pct, "%");

  int stepY = sldY + cardH + pad;
  int halfW = (inW - pad) / 2;
  acbutton(hWin, inX,               stepY, halfW, btnH, "- 5%", 0, 31);
  acbutton(hWin, inX + halfW + pad, stepY, halfW, btnH, "+ 5%", 0, 32);

  int doneY = stepY + btnH + pad;
  ACONTROLP okbtn = acbutton(hWin, inX, doneY, inW, btnH, "Done", 0, 5);
  aw_show_ex(hWin, 4, 0, okbtn);

  int last_applied = cur_pct;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);
    if (m == 31) {
      acslider_step(sld, -1);
      aw_draw(hWin);
    } else if (m == 32) {
      acslider_step(sld, 1);
      aw_draw(hWin);
    } else if (m == 5 || m == 6) {
      ondispatch = 0;
    }
    int now_pct = acslider_getvalue(sld);
    if (now_pct != last_applied) {
      ani_brightness_set_pct(now_pct);
      last_applied = now_pct;
    }
  }
  ani_brightness_set_pct(acslider_getvalue(sld));

  aw_destroy(hWin);
  ag_ccanvas(&bg);
  on_dialog_window = 0;
  aw_unmuteparent(parent, tmpc);
}

static void aw_presets_submenu(AWINDOWP parent) {
  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 2;
  ag_rectopa(agc(), 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);

  int item_cnt = 3;
  int btnH   = agdp() * 20;
  int pad    = aui_is_m3() ? (agdp() * 5) : (agdp() * 2);
  int topPad = aui_is_m3() ? (agdp() * 10) : (agdp() * 2);
  int vpad   = aui_is_m3() ? (agdp() * 3) : (agdp() * 1);
  int winH   = topPad + ((btnH + vpad) * item_cnt) + pad;
  aw_clamp_sheet_layout(item_cnt, &topPad, &pad, &vpad, &btnH, &winH);
  int winW   = aw_modal_width(0, 240);
  int winX   = (agw() - winW) / 2;
  int winY   = agh() - winH;
  int btnY   = winY + topPad;
  int btnX   = winX + pad;
  int btnW   = winW - (pad * 2);

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  aw_draw_bottom_sheet_bg(&bg, winX, winY, winW, winH);

  AWINDOWP hWin = aw(&bg);
  acbutton(hWin, btnX, btnY + ((btnH + vpad) * 0), btnW, btnH, "Save Current Preset (.anipreset)", 0, 21);
  acbutton(hWin, btnX, btnY + ((btnH + vpad) * 1), btnW, btnH, "Load Saved Preset (.anipreset)",   0, 22);
  ACONTROLP backbtn = acbutton(hWin, btnX, btnY + ((btnH + vpad) * 2), btnW, btnH, "Back", 0, 5);
  aw_show_ex(hWin, 1, winY - 1, backbtn);

  byte pick = 0;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);
    if (m == 5)  { ondispatch = 0; }
    if (m == 21) { pick = 1; ondispatch = 0; }
    if (m == 22) { pick = 2; ondispatch = 0; }
  }
  aw_destroy(hWin);
  ag_ccanvas(&bg);
  on_dialog_window = 0;
  aw_unmuteparent(parent, tmpc);

  char path[420] = {0};
  char msgbuf[640];
  if (pick == 1) {
    int n = ani_preset_save("default", path, sizeof(path));
    if (n >= 0) {
      snprintf(msgbuf, sizeof(msgbuf),
               "Saved <b>%d</b> option(s) to:\n\n%s\n\nCompatible with both Touch GUI Reload and BOOTMODE=1 --preset!",
               n, path);
      aw_alert(parent, "Preset Saved", msgbuf, "@confirm", NULL);
    } else {
      aw_alert(parent, "Save Failed", "Could not write preset file (storage may be encrypted or read-only).", "@alert", NULL);
    }
  } else if (pick == 2) {
    int n = ani_preset_load("default", path, sizeof(path));
    if (n > 0) {
      snprintf(msgbuf, sizeof(msgbuf),
               "Loaded <b>%d</b> option(s) from:\n\n%s\n\nWizard controls will restore these saved choices automatically.",
               n, path);
      aw_alert(parent, "Preset Loaded", msgbuf, "@confirm", NULL);
    } else {
      aw_alert(parent, "No Saved Preset", "No saved .anipreset file was found for this project yet.", "@info", NULL);
    }
  }
}

byte aw_themes_submenu(AWINDOWP parent) {
  byte any_changed = 0;
  byte keep_hub = 1;

  while (keep_hub) {
    CANVAS * tmpc = aw_muteparent(parent);
    on_dialog_window = 2;
    ag_rectopa(agc(), 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);

    byte has_bl  = ani_brightness_available();
    byte has_hap = ani_haptics_available();
    byte has_snd = ani_audio_reprobe_now();
    int opt_cnt  = 8 + (has_bl ? 1 : 0) + (has_hap ? 1 : 0);
    byte use_2col = (agw() > agh() && agw() >= agdp() * 200) ? 1 : 0;
    int row_cnt  = use_2col ? (((opt_cnt + 1) / 2) + 1) : (opt_cnt + 1);
    int btnH   = agdp() * (use_2col ? 18 : 20);
    int pad    = aui_is_m3() ? (agdp() * 5) : (agdp() * 2);
    int topPad = aui_is_m3() ? (agdp() * 10) : (agdp() * 2);
    int vpad   = aui_is_m3() ? (agdp() * 3) : (agdp() * 1);
    int winH   = topPad + ((btnH + vpad) * row_cnt) + pad;
    aw_clamp_sheet_layout(row_cnt, &topPad, &pad, &vpad, &btnH, &winH);
    int winW   = use_2col ? aw_modal_width(agdp() * 8, 320) : aw_modal_width(0, 240);
    int winX   = (agw() - winW) / 2;
    int winY   = agh() - winH;
    if (winY < 0) winY = 0;
    int btnY   = winY + topPad;
    int btnX   = winX + pad;
    int btnW   = winW - (pad * 2);
    int colGap = agdp() * 3;
    int colW   = use_2col ? ((btnW - colGap) / 2) : btnW;

    CANVAS alertbg;
    ag_canvas(&alertbg, agw(), agh());
    ag_draw(&alertbg, agc(), 0, 0);
    aw_draw_bottom_sheet_bg(&alertbg, winX, winY, winW, winH);

    char lbl_theme[96], lbl_accent[96], lbl_font[96], lbl_scale[96], lbl_fsize[96];
    char lbl_tr[96], lbl_bl[96], lbl_hap[96], lbl_snd[96], lbl_rot[96];
    int cur_rot = ani_settings_get_touch_rot();
    int cur_scale = ani_settings_get_ui_scale();
    int cur_fsize = ani_settings_get_font_scale();
    const char * rot_name = (cur_rot == 90) ? "90 deg (Landscape)"
                          : (cur_rot == 180) ? "180 deg (Inverted)"
                          : (cur_rot == 270) ? "270 deg (Landscape R)"
                          : "0 deg (Portrait)";
    snprintf(lbl_theme,  sizeof(lbl_theme),  "Theme: %s",          aw_theme_display_name(acfg_var.themename));
    snprintf(lbl_accent, sizeof(lbl_accent), "Accent Color: %s",   aw_accent_display_name(aui_get_user_accent()));
    snprintf(lbl_font,   sizeof(lbl_font),   "Font: %s",           aw_font_display_name(aui_get_user_font()));
    if (cur_scale == 100) {
      snprintf(lbl_scale, sizeof(lbl_scale), "UI Scale (DPI): Balanced (%ddp)", agdp());
    }
    else {
      snprintf(lbl_scale, sizeof(lbl_scale), "UI Scale (DPI): %d%% (%ddp)", cur_scale, agdp());
    }
    if (cur_fsize == 100) {
      snprintf(lbl_fsize, sizeof(lbl_fsize), "Font Size: Balanced (100%%)");
    }
    else {
      snprintf(lbl_fsize, sizeof(lbl_fsize), "Font Size: %d%%", cur_fsize);
    }
    snprintf(lbl_tr,     sizeof(lbl_tr),     "Transition: %s",     aw_transition_display_name(aui_get_user_transition()));
    snprintf(lbl_bl,     sizeof(lbl_bl),     "Brightness: %d%%",   ani_brightness_get_pct());
    snprintf(lbl_hap,    sizeof(lbl_hap),    "Haptics: %s",        ani_settings_get_haptics() ? "ON" : "OFF");
    snprintf(lbl_snd,    sizeof(lbl_snd),    has_snd ? "Sound Pack: %s" : "Sound Pack: %s (No Card)",
             aw_sound_pack_display_name());
    snprintf(lbl_rot,    sizeof(lbl_rot),    "Screen Rotation: %s", rot_name);

    char * opt_lbls[12];
    byte   opt_msgs[12];
    int    oi = 0;
    opt_lbls[oi] = lbl_theme;  opt_msgs[oi++] = 15;
    opt_lbls[oi] = lbl_accent; opt_msgs[oi++] = 19;
    opt_lbls[oi] = lbl_font;   opt_msgs[oi++] = 16;
    opt_lbls[oi] = lbl_scale;  opt_msgs[oi++] = 24;
    opt_lbls[oi] = lbl_fsize;  opt_msgs[oi++] = 25;
    opt_lbls[oi] = lbl_tr;     opt_msgs[oi++] = 18;
    if (has_bl) {
      opt_lbls[oi] = lbl_bl;   opt_msgs[oi++] = 20;
    }
    if (has_hap) {
      opt_lbls[oi] = lbl_hap;  opt_msgs[oi++] = 21;
    }
    opt_lbls[oi] = lbl_snd;    opt_msgs[oi++] = 22;
    opt_lbls[oi] = lbl_rot;    opt_msgs[oi++] = 23;

    AWINDOWP hWin = aw(&alertbg);
    int bi;
    for (bi = 0; bi < oi; bi++) {
      int bx, by, bw;
      if (use_2col) {
        int r = bi / 2;
        int c = bi % 2;
        bx = btnX + (c * (colW + colGap));
        by = btnY + ((btnH + vpad) * r);
        bw = (bi == oi - 1 && (oi % 2) == 1) ? btnW : colW;
      }
      else {
        bx = btnX;
        by = btnY + ((btnH + vpad) * bi);
        bw = btnW;
      }
      acbutton(hWin, bx, by, bw, btnH, opt_lbls[bi], 0, opt_msgs[bi]);
    }
    int doneRow = use_2col ? ((oi + 1) / 2) : oi;
    ACONTROLP backbtn = acbutton(hWin, btnX, btnY + ((btnH + vpad) * doneRow), btnW, btnH, "Done", 0, 5);
    int shX = (winX > 2) ? (winX - 2) : 0;
    int shY = (winY > 2) ? (winY - 2) : 0;
    int shW = (shX + winW + 4 <= agw()) ? (winW + 4) : (agw() - shX);
    aw_show_ex2(hWin, 1, shX, shY, shW, agh() - shY, backbtn);

    byte ondispatch = 1;
    byte pick = 0;
    while (ondispatch) {
      dword msg = aw_dispatch(hWin);
      switch (aw_gm(msg)) {
        case 5:  ondispatch = 0; break;
        case 7:  pick = 9; ondispatch = 0; break;
        case 15: pick = 1; ondispatch = 0; break;
        case 19: pick = 4; ondispatch = 0; break;
        case 16: pick = 2; ondispatch = 0; break;
        case 18: pick = 3; ondispatch = 0; break;
        case 20: pick = 5; ondispatch = 0; break;
        case 21: pick = 6; ondispatch = 0; break;
        case 22: pick = 7; ondispatch = 0; break;
        case 23: pick = 8; ondispatch = 0; break;
        case 24: pick = 10; ondispatch = 0; break;
        case 25: pick = 11; ondispatch = 0; break;
      }
    }

    aw_destroy(hWin);
    ag_ccanvas(&alertbg);
    on_dialog_window = 0;
    aw_unmuteparent(parent, tmpc);

    if (pick == 1) {
      if (aw_theme_dialog(parent)) any_changed = 1;
    }
    else if (pick == 4) {
      if (aw_accent_dialog(parent)) any_changed = 1;
    }
    else if (pick == 2) {
      if (aw_font_dialog(parent)) any_changed = 1;
    }
    else if (pick == 10) {
      if (aw_ui_scale_dialog(parent)) {
        any_changed = 1;
        aw_reopen_appearance = 1;
        keep_hub = 0;
      }
    }
    else if (pick == 11) {
      if (aw_font_scale_dialog(parent)) {
        any_changed = 1;
        aw_reopen_appearance = 1;
        keep_hub = 0;
      }
    }
    else if (pick == 3) {
      aw_transition_dialog(parent);
    }
    else if (pick == 5) {
      aw_brightness_dialog(parent);
    }
    else if (pick == 6) {
      byte next = ani_settings_get_haptics() ? 0 : 1;
      ani_settings_set_haptics(next);
      if (next) vibrate(15);
    }
    else if (pick == 7) {
      aw_sound_pack_dialog(parent);
    }
    else if (pick == 8) {
      ani_settings_cycle_touch_rot();
      vibrate(15);
      ani_audio_play("tap");
      any_changed = 1;
      aw_reopen_appearance = 1;
      keep_hub = 0; /* Redraw active screen in new orientation and keep Appearance Hub open! */
    }
    else if (pick == 9) {
      any_changed = 1;
      aw_reopen_appearance = 1;
      keep_hub = 0;
    }
    else {
      keep_hub = 0;
    }
  }
  return any_changed ? 3 : 0;
}

byte aw_showmenu(AWINDOWP parent) {
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 2;
  ag_rectopa(agc(),   0, 0, agw(), agh(), AG_COLOR_BLACK, 180);
  byte in_fm = afm_is_active();
  int opt_cnt = in_fm ? 3 : 5;
  byte use_2col = (agw() > agh() && agw() >= agdp() * 200) ? 1 : 0;
  int row_cnt = use_2col ? (((opt_cnt + 1) / 2) + 1) : (opt_cnt + 1);
  int btnH   = agdp() * 20;
  int pad    = aui_is_m3() ? (agdp() * 5) : (agdp() * 2);
  int topPad = aui_is_m3() ? (agdp() * 10) : (agdp() * 2);
  int vpad   = aui_is_m3() ? (agdp() * 3) : (agdp() * 1);
  int winH   = topPad + ((btnH + vpad) * row_cnt) + pad;
  aw_clamp_sheet_layout(row_cnt, &topPad, &pad, &vpad, &btnH, &winH);
  int winW   = use_2col ? aw_modal_width(agdp() * 8, 300) : aw_modal_width(0, 240);
  int winX   = (agw() - winW) / 2;
  int winY   = agh() - winH;
  if (winY < 0) winY = 0;
  int btnY   = winY + topPad;
  int btnX   = winX + pad;
  int btnW   = winW - (pad * 2);
  int colGap = agdp() * 3;
  int colW   = use_2col ? ((btnW - colGap) / 2) : btnW;
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  //-- Draw Window Background (Material 3 Modal Bottom Sheet on AMOLED)
  aw_draw_bottom_sheet_bg(&alertbg, winX, winY, winW, winH);
  //-- Create Window (Top -> Bottom: About, Appearance, Presets, Filemanager, Exit, Back)
  char * mlbls[6];
  byte   mmsgs[6];
  int    mi = 0;
  mlbls[mi] = acfg_var.text_about;      mmsgs[mi++] = 11;
  mlbls[mi] = "Appearance";             mmsgs[mi++] = 15;
  if (!in_fm) {
    mlbls[mi] = "Presets (.anipreset)"; mmsgs[mi++] = 18;
    mlbls[mi] = "Filemanager";          mmsgs[mi++] = 17;
  }
  mlbls[mi] = "Exit";                   mmsgs[mi++] = 14;
  AWINDOWP hWin   = aw(&alertbg);
  int bi;
  for (bi = 0; bi < mi; bi++) {
    int bx, by, bw;
    if (use_2col) {
      int r = bi / 2;
      int c = bi % 2;
      bx = btnX + (c * (colW + colGap));
      by = btnY + ((btnH + vpad) * r);
      bw = (bi == mi - 1 && (mi % 2) == 1) ? btnW : colW;
    }
    else {
      bx = btnX;
      by = btnY + ((btnH + vpad) * bi);
      bw = btnW;
    }
    acbutton(hWin, bx, by, bw, btnH, mlbls[bi], 0, mmsgs[bi]);
  }
  int backRow = use_2col ? ((mi + 1) / 2) : mi;
  ACONTROLP backbtn = acbutton(hWin, btnX, btnY + ((btnH + vpad) * backRow), btnW, btnH, acfg_var.text_back, 0, 5);
  /* Focus Back button subtly instead of screaming highlight on About */
  int mshX = (winX > 2) ? (winX - 2) : 0;
  int mshY = (winY > 2) ? (winY - 2) : 0;
  int mshW = (mshX + winW + 4 <= agw()) ? (winW + 4) : (agw() - mshX);
  aw_show_ex2(hWin, 1, mshX, mshY, mshW, agh() - mshY, backbtn);
  byte ondispatch = 1;
  byte res        = 0;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 5:
        ondispatch = 0;
        break;
        
      case 11:
        res = 1;
        ondispatch = 0;
        break;
        
      case 12:
        res = 2;
        ondispatch = 0;
        break;
        
      case 13:
        res = 3;
        ondispatch = 0;
        break;
        
      case 14:
        res = 4;
        ondispatch = 0;
        break;
        
      case 15:
        res = 5;
        ondispatch = 0;
        break;

      case 17:
        res = 7;
        ondispatch = 0;
        break;

      case 18:
        res = 8;
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmuteparent(parent, tmpc);
  
  if (res == 1) {
    aw_about_dialog(parent);
  }
  else if (res == 2) {
    aw_help_dialog(parent);
  }
  else if (res == 3) {
    aw_calibtools(parent);
  }
  else if (res == 4) {
    byte res = aw_confirm(parent, AROMA_NAME " " AROMA_VERSION, acfg_var.text_quit_msg, "@alert", NULL, NULL);
    
    if (res) {
      return 2;
    }
  }
  else if (res == 5) {
    return aw_themes_submenu(parent);
  }
  else if (res == 7) {
    afm_run(parent, NULL);
    return 3;
  }
  else if (res == 8) {
    aw_presets_submenu(parent);
    return 3;
  }
  
  return 0;
}