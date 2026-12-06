/*
 * Copyright (C) 2026 Miustone (AROMA-Next-Installer)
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
 * Declarative Wizard Mode (`ani-wizard.json`) for AROMA-Next-Installer.
 * Runs standalone when META-INF/com/google/android/ani-wizard.json (or aroma/ani-wizard.json)
 * is present in the ZIP, or callable from classic Edify via wizard("path.json").
 * Renders identically across Recovery 32-bit Touch GUI and BOOTMODE=1 Volume Key Mode.
 */

#include "aui_wizard.h"
#include "../libs/ani_json.h"
#include "../libs/ani_wizard_eval.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIZ_MAX_HISTORY 128
#define WIZ_MAX_ITEMS   128

enum {
  WIZ_ACT_NEXT   = 1,
  WIZ_ACT_BACK   = 2,
  WIZ_ACT_QUIT   = 3,
  WIZ_ACT_REDRAW = 4
};

typedef struct {
  ani_wiz_state_t st;
  char output_prop[128];
  char output_env[128];
  byte installed;
} wiz_ctx_t;

/* Run a shell probe command and return trimmed first line into out. */
static int wiz_run_probe(const char * cmd, char * out, size_t out_sz) {
  if (!cmd || !cmd[0] || !out || out_sz == 0) return 0;
  out[0] = '\0';
  FILE * fp = popen(cmd, "r");
  if (!fp) return 0;
  size_t total = 0;
  char buf[256];
  while (fgets(buf, sizeof(buf), fp) != NULL && total + 1 < out_sz) {
    size_t n = strlen(buf);
    if (total + n >= out_sz) n = out_sz - 1 - total;
    memcpy(out + total, buf, n);
    total += n;
  }
  out[total] = '\0';
  int rc = pclose(fp);
  while (total > 0 && (out[total - 1] == '\n' || out[total - 1] == '\r' ||
                       out[total - 1] == ' '  || out[total - 1] == '\t')) {
    out[--total] = '\0';
  }
  return (rc == 0 && total > 0) ? 1 : 0;
}

static void wiz_seed_builtins(wiz_ctx_t * ctx) {
  char slot[16];
  slot[0] = '\0';
  aui_get_slot_suffix(slot, sizeof(slot));
  ani_wiz_state_set(&ctx->st, "slot", slot[0] ? slot : "none", 1);
  ani_wiz_state_set(&ctx->st, "bootmode", ag_android_is_booted_env() ? "1" : "0", 1);
  ani_wiz_state_set(&ctx->st, "volkey", a_volkey_mode() ? "1" : "0", 1);

  char buf[32];
  snprintf(buf, sizeof(buf), "%d", a_volkey_mode() ? 0 : agdp());
  ani_wiz_state_set(&ctx->st, "dpi", buf, 1);

#if defined(__aarch64__)
  ani_wiz_state_set(&ctx->st, "arch", "arm64-v8a", 1);
#elif defined(__arm__)
  ani_wiz_state_set(&ctx->st, "arch", "armeabi-v7a", 1);
#elif defined(__x86_64__)
  ani_wiz_state_set(&ctx->st, "arch", "x86_64", 1);
#else
  ani_wiz_state_set(&ctx->st, "arch", "unknown", 1);
#endif
  ani_wiz_state_set(&ctx->st, "ani_version", AROMA_VERSION, 1);
}

static void wiz_flush_outputs(const wiz_ctx_t * ctx) {
  char full[512];
  if (ctx->output_prop[0]) {
    snprintf(full, sizeof(full), "%s/%s", AROMA_TMP, ctx->output_prop);
    ani_wiz_write_prop(&ctx->st, full, 0);
  }
  if (ctx->output_env[0]) {
    snprintf(full, sizeof(full), "%s/%s", AROMA_TMP, ctx->output_env);
    ani_wiz_write_env(&ctx->st, full, 1);
  }
}

static void wiz_apply_header_config(wiz_ctx_t * ctx, const ani_json_val_t * root) {
  const char * s;
  if ((s = ani_json_str(ani_json_obj_get(root, "title"), NULL)) != NULL) {
    snprintf(acfg()->rom_name, sizeof(acfg()->rom_name), "%s", s);
    ani_wiz_state_set(&ctx->st, "wizard_title", s, 1);
  }
  if ((s = ani_json_str(ani_json_obj_get(root, "version"), NULL)) != NULL) {
    snprintf(acfg()->rom_version, sizeof(acfg()->rom_version), "%s", s);
    ani_wiz_state_set(&ctx->st, "wizard_version", s, 1);
  }
  if ((s = ani_json_str(ani_json_obj_get(root, "author"), NULL)) != NULL) {
    snprintf(acfg()->rom_author, sizeof(acfg()->rom_author), "%s", s);
    ani_wiz_state_set(&ctx->st, "wizard_author", s, 1);
  }
  if ((s = ani_json_str(ani_json_obj_get(root, "device"), NULL)) != NULL) {
    snprintf(acfg()->rom_device, sizeof(acfg()->rom_device), "%s", s);
    ani_wiz_state_set(&ctx->st, "wizard_device", s, 1);
  }
  if ((s = ani_json_str(ani_json_obj_get(root, "date"), NULL)) != NULL) {
    snprintf(acfg()->rom_date, sizeof(acfg()->rom_date), "%s", s);
    ani_wiz_state_set(&ctx->st, "wizard_date", s, 1);
  }

  /* Apply script-recommended appearance only when user hasn't saved a persistent override */
  if (!aroma_has_user_theme) {
    s = ani_json_str(ani_json_obj_get(root, "theme"), "amoled");
    if (s && aui_theme_exists(s)) {
      snprintf(aroma_theme_request, sizeof(aroma_theme_request), "%s", s);
      aroma_theme_new_request = 1;
      aui_isbgredraw = 1;
    }
  }
  if (!aroma_has_user_accent) {
    s = ani_json_str(ani_json_obj_get(root, "accent"), NULL);
    if (s && s[0]) {
      aui_set_user_accent_nosave(s);
    }
  }
  if (!aroma_has_user_transition) {
    s = ani_json_str(ani_json_obj_get(root, "transition"), NULL);
    if (s && s[0]) {
      aui_set_user_transition_nosave(s);
    }
  }
  if (!aroma_has_user_font) {
    s = ani_json_str(ani_json_obj_get(root, "font"), NULL);
    if (s && s[0]) {
      char ttf[96];
      if (strstr(s, ".ttf")) {
        snprintf(ttf, sizeof(ttf), "%s", s);
      } else if (strcmp(s, "roboto") == 0) {
        snprintf(ttf, sizeof(ttf), "Roboto-Regular.ttf");
      } else if (strcmp(s, "inter") == 0) {
        snprintf(ttf, sizeof(ttf), "Inter-Regular.ttf");
      } else if (strcmp(s, "outfit") == 0) {
        snprintf(ttf, sizeof(ttf), "Outfit-Regular.ttf");
      } else if (strcmp(s, "ubuntu") == 0) {
        snprintf(ttf, sizeof(ttf), "Ubuntu-Regular.ttf");
      } else if (strcmp(s, "jetbrainsmono") == 0) {
        snprintf(ttf, sizeof(ttf), "JetBrainsMono-Regular.ttf");
      } else {
        snprintf(ttf, sizeof(ttf), "GoogleSans-Regular.ttf");
      }
      if (aui_font_exists(ttf)) {
        aui_set_user_font_nosave(s, ttf);
      }
    }
  }

  /* Output filenames */
  s = ani_json_str(ani_json_obj_get(root, "output_prop"), "wizard.prop");
  snprintf(ctx->output_prop, sizeof(ctx->output_prop), "%s", s ? s : "wizard.prop");

  const ani_json_val_t * env_v = ani_json_obj_get(root, "output_env");
  if (env_v && env_v->type == ANI_JSON_BOOL && !env_v->u.boolean) {
    ctx->output_env[0] = '\0';
  } else {
    s = ani_json_str(env_v, "install.env");
    snprintf(ctx->output_env, sizeof(ctx->output_env), "%s", s ? s : "install.env");
  }

  /* Seed defaults */
  const ani_json_val_t * defs = ani_json_obj_get(root, "defaults");
  size_t dcnt = ani_json_obj_len(defs);
  for (size_t i = 0; i < dcnt; i++) {
    const char * k = ani_json_obj_key(defs, i);
    const ani_json_val_t * v = ani_json_obj_val(defs, i);
    char sbuf[512];
    ani_json_to_str(v, sbuf, sizeof(sbuf));
    ani_wiz_state_set(&ctx->st, k, sbuf, 0);
  }

  /* Execute shell probes */
  const ani_json_val_t * probes = ani_json_obj_get(root, "probes");
  size_t pcnt = ani_json_arr_len(probes);
  for (size_t i = 0; i < pcnt; i++) {
    const ani_json_val_t * pr = ani_json_arr_get(probes, i);
    const char * k   = ani_json_str(ani_json_obj_get(pr, "key"), NULL);
    const char * cmd = ani_json_str(ani_json_obj_get(pr, "cmd"), NULL);
    const char * fb  = ani_json_str(ani_json_obj_get(pr, "default"), "");
    if (!k || !k[0]) continue;
    char out[512];
    if (cmd && cmd[0] && wiz_run_probe(cmd, out, sizeof(out))) {
      ani_wiz_state_set(&ctx->st, k, out, 1);
    } else {
      ani_wiz_state_set(&ctx->st, k, fb ? fb : "", 1);
    }
  }
}

/* Draw standard wizard header (icon + subtitle) and compute body rectangle */
static void wiz_draw_page_chrome(const char * title, const char * subtitle, const char * icon,
                                 int * out_chkY, int * out_chkH, int * out_btnY, int * out_bntH, int * out_pad) {
  aui_sync_theme_and_font();
  aui_setbg((char *) title);

  int pad  = agdp() * 4;
  int chkW = agw() - (pad * 2);
  int bntH = agdp() * 20;
  int chkH = agh() - (aui_minY + bntH + (pad * 4));
  int chkY = aui_minY + pad;
  int btnY = chkY + chkH + (pad * 2);

  aui_drawnav(&aui_win_bg, 0, btnY - pad, agw(), bntH + (pad * 2));

  if ((subtitle && subtitle[0]) || (icon && icon[0])) {
    PNGCANVAS ap;
    byte imgE = 0;
    int imgA = 0, imgW = 0, imgH = 0;
    int tifX = pad * 2, imgX = pad;
    int tifY = chkY, imgY = chkY;

    if (icon && icon[0] && apng_load(&ap, (char *) icon)) {
      imgE = 1;
      imgW = min(ap.w, agdp() * 30);
      imgH = min(ap.h, agdp() * 30);
      imgA = imgW;
      tifX += imgA;
    }

    int txtH = (subtitle && subtitle[0]) ? ag_txtheight(chkW - ((pad * 2) + imgA), subtitle, 0) : 0;
    if (imgE) {
      if (txtH < imgH) {
        tifY += (imgH - txtH) / 2;
        txtH = imgH;
      }
      apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
      apng_close(&ap);
    }
    if (subtitle && subtitle[0]) {
      ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, subtitle, acfg()->winbg, 0);
      ag_text(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX, tifY, subtitle, acfg()->winfg, 0);
    }
    if (txtH > 0) {
      chkY += txtH + pad;
      chkH -= txtH + pad;
    }
  }

  *out_chkY = chkY;
  *out_chkH = chkH;
  *out_btnY = btnY;
  *out_bntH = bntH;
  *out_pad  = pad;
}

static ACONTROLP wiz_add_nav_buttons(AWINDOWP hWin, int btnY, int bntH, byte can_back, const char * next_lbl) {
  int nHeight = bntH + agdp() * 4;
  int nLeft = 0, nWidth = 0;
  aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
  int nY = btnY - agdp() * 2;
  if (can_back) {
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(), acfg()->text_back, 4, 5);
  }
  imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight,
         aui_next_icon(), (char *) (next_lbl && next_lbl[0] ? next_lbl : acfg()->text_next), 5, 6);
  return imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
}

static int wiz_find_page_by_id(const ani_json_val_t * pages, const char * id) {
  if (!pages || !id || !id[0]) return -1;
  size_t n = ani_json_arr_len(pages);
  for (size_t i = 0; i < n; i++) {
    const ani_json_val_t * pg = ani_json_arr_get(pages, i);
    const char * pid = ani_json_str(ani_json_obj_get(pg, "id"), NULL);
    if (pid && strcmp(pid, id) == 0) return (int) i;
  }
  return -1;
}

/* ======================== Individual Page Renderers ======================== */

static int wiz_page_view_or_text(wiz_ctx_t * ctx, const ani_json_val_t * page,
                                 const char * title, const char * subtitle, const char * icon,
                                 byte can_back, byte anim_dir, byte is_textbox) {
  char body_raw[16384];
  body_raw[0] = '\0';

  const char * zfile = ani_json_str(ani_json_obj_get(page, "file"), NULL);
  if (zfile && zfile[0]) {
    char * loaded = aui_readfromzip((char *) zfile);
    if (loaded) {
      snprintf(body_raw, sizeof(body_raw), "%s", loaded);
      free(loaded);
    }
  }
  if (body_raw[0] == '\0') {
    const char * t = ani_json_str(ani_json_obj_get(page, "text"), "");
    snprintf(body_raw, sizeof(body_raw), "%s", t ? t : "");
  }

  char body[16384];
  ani_wiz_interpolate(&ctx->st, body_raw, body, sizeof(body));

  const char * agree_lbl_raw = ani_json_str(ani_json_obj_get(page, "agree_label"), NULL);
  char agree_lbl[256];
  agree_lbl[0] = '\0';
  if (agree_lbl_raw && agree_lbl_raw[0]) {
    ani_wiz_interpolate(&ctx->st, agree_lbl_raw, agree_lbl, sizeof(agree_lbl));
  }
  int agree_req = ani_json_bool(ani_json_obj_get(page, "agree_required"), agree_lbl[0] ? 1 : 0);
  const char * agree_key = ani_json_str(ani_json_obj_get(page, "agree_key"), NULL);
  const char * next_lbl  = ani_json_str(ani_json_obj_get(page, "next_label"), acfg()->text_next);

  if (a_volkey_mode()) {
    byte go_back = 0, go_exit = 0, checked = 0;
    if (is_textbox) {
      char * vargs[6] = { (char *) title, (char *) subtitle, (char *) icon, body,
                          agree_lbl[0] ? agree_lbl : (char *) "", (char *) "Please accept to continue." };
      avk_textbox(agree_lbl[0] ? 0 : 1, agree_lbl[0] ? 6 : 4, vargs, can_back, &go_back, &go_exit);
      if (go_exit) return WIZ_ACT_QUIT;
      if (go_back && can_back) return WIZ_ACT_BACK;
      if (agree_key && agree_key[0]) ani_wiz_state_set(&ctx->st, agree_key, "1", 0);
      return WIZ_ACT_NEXT;
    } else {
      char * vargs[5] = { (char *) title, body, (char *) icon, agree_lbl, (char *) next_lbl };
      avk_viewbox(agree_lbl[0] ? 0 : 1, agree_lbl[0] ? 5 : 4, vargs, can_back, &go_back, &checked);
      if (go_back && can_back) return WIZ_ACT_BACK;
      if (agree_key && agree_key[0]) ani_wiz_state_set(&ctx->st, agree_key, checked ? "1" : "0", 0);
      return WIZ_ACT_NEXT;
    }
  }

  int chkY, chkH, btnY, bntH, pad;
  wiz_draw_page_chrome(title, subtitle, icon, &chkY, &chkH, &btnY, &bntH, &pad);

  AWINDOWP hWin = aw(&aui_win_bg);
  ACONTROLP cb = NULL;
  if (agree_lbl[0]) {
    int cbH = agdp() * 22;
    actext(hWin, pad, chkY, agw() - (pad * 2), chkH - cbH - pad, body, 0);
    byte init_chk = (agree_key && ani_wiz_state_get(&ctx->st, agree_key) &&
                     strcmp(ani_wiz_state_get(&ctx->st, agree_key), "1") == 0) ? 1 : 0;
    cb = accb(hWin, pad, chkY + chkH - cbH, agw() - (pad * 2), cbH, agree_lbl, init_chk);
  } else {
    actext(hWin, pad, chkY, agw() - (pad * 2), chkH, body, 0);
  }

  ACONTROLP menubtn = wiz_add_nav_buttons(hWin, btnY, bntH, can_back, next_lbl);
  aw_show_ex(hWin, anim_dir, 0, menubtn);

  int act = WIZ_ACT_NEXT;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6:
        if (cb && agree_req && !accb_ischecked(cb)) {
          aw_alert(hWin, (char *) title, "Please check the agreement box to continue.", "@alert", acfg()->text_ok);
        } else {
          if (cb && agree_key && agree_key[0]) {
            ani_wiz_state_set(&ctx->st, agree_key, accb_ischecked(cb) ? "1" : "0", 0);
          }
          act = WIZ_ACT_NEXT;
          ondispatch = 0;
        }
        break;
      case 5:
        if (can_back) { act = WIZ_ACT_BACK; ondispatch = 0; }
        break;
      case 4:
        act = WIZ_ACT_QUIT;
        ondispatch = 0;
        break;
      case 7:
        act = WIZ_ACT_REDRAW;
        ondispatch = 0;
        break;
      case 8:
        if (ctx->installed && ani_log_has_install_log()) {
          ani_log_show_save_dialog(hWin);
        }
        break;
    }
  }
  aw_destroy(hWin);
  return act;
}

static int wiz_page_selectbox(wiz_ctx_t * ctx, const ani_json_val_t * page,
                              const char * title, const char * subtitle, const char * icon,
                              byte can_back, byte anim_dir) {
  const char * key  = ani_json_str(ani_json_obj_get(page, "key"), "selected");
  const char * prop = ani_json_str(ani_json_obj_get(page, "prop"), NULL);
  const ani_json_val_t * items = ani_json_obj_get(page, "items");
  size_t icnt = ani_json_arr_len(items);
  if (icnt == 0) return WIZ_ACT_NEXT;

  const char * cur_val = ani_wiz_state_get(&ctx->st, key);
  char ids[WIZ_MAX_ITEMS][128];
  char titles[WIZ_MAX_ITEMS][256];
  char descs[WIZ_MAX_ITEMS][512];
  byte is_sel[WIZ_MAX_ITEMS];
  int vis_cnt = 0;
  int chosen_idx = -1;

  for (size_t i = 0; i < icnt && vis_cnt < WIZ_MAX_ITEMS; i++) {
    const ani_json_val_t * it = ani_json_arr_get(items, i);
    const char * cond = ani_json_str(ani_json_obj_get(it, "visible_if"), NULL);
    if (!ani_wiz_eval_cond(&ctx->st, cond)) continue;

    const char * iid = ani_json_str(ani_json_obj_get(it, "id"), NULL);
    if (!iid) iid = ani_json_str(ani_json_obj_get(it, "value"), NULL);
    if (iid && iid[0]) {
      snprintf(ids[vis_cnt], sizeof(ids[vis_cnt]), "%s", iid);
    } else {
      snprintf(ids[vis_cnt], sizeof(ids[vis_cnt]), "%d", vis_cnt + 1);
    }
    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(it, "title"), ids[vis_cnt]),
                        titles[vis_cnt], sizeof(titles[vis_cnt]));
    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(it, "desc"), ""),
                        descs[vis_cnt], sizeof(descs[vis_cnt]));

    is_sel[vis_cnt] = 0;
    if (cur_val && strcmp(cur_val, ids[vis_cnt]) == 0) {
      chosen_idx = vis_cnt;
    } else if (chosen_idx < 0 && !cur_val && ani_json_bool(ani_json_obj_get(it, "default"), 0)) {
      chosen_idx = vis_cnt;
    }
    vis_cnt++;
  }
  if (vis_cnt == 0) return WIZ_ACT_NEXT;
  if (chosen_idx < 0) chosen_idx = 0;
  is_sel[chosen_idx] = 1;

  if (a_volkey_mode()) {
    char prop_path[512];
    snprintf(prop_path, sizeof(prop_path), "%s/%s", AROMA_TMP,
             (prop && prop[0]) ? prop : "_wiz_sel.prop");
    char * vargs[4 + WIZ_MAX_ITEMS * 3];
    char def_s[WIZ_MAX_ITEMS][4];
    int argc = 0;
    vargs[argc++] = (char *) title;
    vargs[argc++] = (char *) subtitle;
    vargs[argc++] = (char *) icon;
    vargs[argc++] = (char *) ((prop && prop[0]) ? prop : "_wiz_sel.prop");
    for (int i = 0; i < vis_cnt; i++) {
      snprintf(def_s[i], sizeof(def_s[i]), "%d", is_sel[i] ? 1 : 0);
      vargs[argc++] = titles[i];
      vargs[argc++] = descs[i];
      vargs[argc++] = def_s[i];
    }
    byte go_back = 0;
    avk_selectbox(argc, vargs, prop_path, can_back, &go_back);
    if (go_back && can_back) return WIZ_ACT_BACK;
    char * sres = aui_parseprop(prop_path, "selected.0");
    if (!sres) sres = aui_parseprop(prop_path, "selected.1");
    int sidx = sres ? (atoi(sres) - 1) : chosen_idx;
    if (sres) free(sres);
    if (sidx < 0 || sidx >= vis_cnt) sidx = chosen_idx;
    ani_wiz_state_set(&ctx->st, key, ids[sidx], 0);
    return WIZ_ACT_NEXT;
  }

  int chkY, chkH, btnY, bntH, pad;
  wiz_draw_page_chrome(title, subtitle, icon, &chkY, &chkH, &btnY, &bntH, &pad);

  AWINDOWP hWin = aw(&aui_win_bg);
  ACONTROLP opt1 = acopt(hWin, 0, chkY, agw(), chkH + pad);
  for (int i = 0; i < vis_cnt; i++) {
    acopt_add(opt1, titles[i], descs[i], is_sel[i]);
  }
  ACONTROLP menubtn = wiz_add_nav_buttons(hWin, btnY, bntH, can_back,
                                          ani_json_str(ani_json_obj_get(page, "next_label"), acfg()->text_next));
  aw_show_ex(hWin, anim_dir, 0, menubtn);

  int act = WIZ_ACT_NEXT;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6: act = WIZ_ACT_NEXT; ondispatch = 0; break;
      case 5: if (can_back) { act = WIZ_ACT_BACK; ondispatch = 0; } break;
      case 4: act = WIZ_ACT_QUIT; ondispatch = 0; break;
      case 7: act = WIZ_ACT_REDRAW; ondispatch = 0; break;
    }
  }

  int sel = acopt_getselectedindex(opt1, 0);
  if (sel >= 0 && sel < vis_cnt) {
    ani_wiz_state_set(&ctx->st, key, ids[sel], 0);
    if (prop && prop[0]) {
      char ppath[512];
      snprintf(ppath, sizeof(ppath), "%s/%s", AROMA_TMP, prop);
      aui_set_prop_key(ppath, key, ids[sel]);
      char idx_s[16];
      snprintf(idx_s, sizeof(idx_s), "%d", sel + 1);
      aui_set_prop_key(ppath, "selected.0", idx_s);
    }
  }
  aw_destroy(hWin);
  return act;
}

static int wiz_page_checkbox(wiz_ctx_t * ctx, const ani_json_val_t * page,
                             const char * title, const char * subtitle, const char * icon,
                             byte can_back, byte anim_dir) {
  const char * prop = ani_json_str(ani_json_obj_get(page, "prop"), NULL);
  const ani_json_val_t * items = ani_json_obj_get(page, "items");
  size_t icnt = ani_json_arr_len(items);
  if (icnt == 0) return WIZ_ACT_NEXT;

  char keys[WIZ_MAX_ITEMS][128];
  char titles[WIZ_MAX_ITEMS][256];
  char descs[WIZ_MAX_ITEMS][512];
  byte is_grp[WIZ_MAX_ITEMS];
  byte is_chk[WIZ_MAX_ITEMS];
  int vis_cnt = 0;

  for (size_t i = 0; i < icnt && vis_cnt < WIZ_MAX_ITEMS; i++) {
    const ani_json_val_t * it = ani_json_arr_get(items, i);
    const char * cond = ani_json_str(ani_json_obj_get(it, "visible_if"), NULL);
    if (!ani_wiz_eval_cond(&ctx->st, cond)) continue;

    byte grp = ani_json_bool(ani_json_obj_get(it, "group"), 0) ? 1 : 0;
    const char * k = ani_json_str(ani_json_obj_get(it, "key"), NULL);
    if (!k) k = ani_json_str(ani_json_obj_get(it, "id"), NULL);
    if (k && k[0]) {
      snprintf(keys[vis_cnt], sizeof(keys[vis_cnt]), "%s", k);
    } else {
      snprintf(keys[vis_cnt], sizeof(keys[vis_cnt]), "item_%d", vis_cnt + 1);
    }
    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(it, "title"), keys[vis_cnt]),
                        titles[vis_cnt], sizeof(titles[vis_cnt]));
    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(it, "desc"), ""),
                        descs[vis_cnt], sizeof(descs[vis_cnt]));
    is_grp[vis_cnt] = grp;

    const char * cur = ani_wiz_state_get(&ctx->st, keys[vis_cnt]);
    if (cur != NULL) {
      is_chk[vis_cnt] = (strcmp(cur, "1") == 0 || strcmp(cur, "true") == 0) ? 1 : 0;
    } else {
      is_chk[vis_cnt] = ani_json_bool(ani_json_obj_get(it, "default"), 0) ? 1 : 0;
    }
    vis_cnt++;
  }
  if (vis_cnt == 0) return WIZ_ACT_NEXT;

  if (a_volkey_mode()) {
    char prop_path[512];
    snprintf(prop_path, sizeof(prop_path), "%s/%s", AROMA_TMP,
             (prop && prop[0]) ? prop : "_wiz_chk.prop");
    char * vargs[4 + WIZ_MAX_ITEMS * 3];
    char def_s[WIZ_MAX_ITEMS][4];
    int argc = 0;
    vargs[argc++] = (char *) title;
    vargs[argc++] = (char *) subtitle;
    vargs[argc++] = (char *) icon;
    vargs[argc++] = (char *) ((prop && prop[0]) ? prop : "_wiz_chk.prop");
    for (int i = 0; i < vis_cnt; i++) {
      snprintf(def_s[i], sizeof(def_s[i]), "%d", is_grp[i] ? 2 : (is_chk[i] ? 1 : 0));
      vargs[argc++] = titles[i];
      vargs[argc++] = descs[i];
      vargs[argc++] = def_s[i];
    }
    byte go_back = 0;
    avk_checkbox(argc, vargs, prop_path, can_back, &go_back);
    if (go_back && can_back) return WIZ_ACT_BACK;
    int g = 0, idx_in_g = 0;
    for (int i = 0; i < vis_cnt; i++) {
      if (is_grp[i]) { g++; idx_in_g = 0; continue; }
      idx_in_g++;
      char pk[32];
      snprintf(pk, sizeof(pk), "item.%d.%d", g, idx_in_g);
      char * v = aui_parseprop(prop_path, pk);
      ani_wiz_state_set(&ctx->st, keys[i], (v && strcmp(v, "1") == 0) ? "1" : "0", 0);
      if (v) free(v);
    }
    return WIZ_ACT_NEXT;
  }

  int chkY, chkH, btnY, bntH, pad;
  wiz_draw_page_chrome(title, subtitle, icon, &chkY, &chkH, &btnY, &bntH, &pad);

  AWINDOWP hWin = aw(&aui_win_bg);
  ACONTROLP chk1 = accheck(hWin, 0, chkY, agw(), chkH + pad);
  for (int i = 0; i < vis_cnt; i++) {
    if (is_grp[i]) accheck_addgroup(chk1, titles[i], descs[i]);
    else           accheck_add(chk1, titles[i], descs[i], is_chk[i]);
  }
  ACONTROLP menubtn = wiz_add_nav_buttons(hWin, btnY, bntH, can_back,
                                          ani_json_str(ani_json_obj_get(page, "next_label"), acfg()->text_next));
  aw_show_ex(hWin, anim_dir, 0, menubtn);

  int act = WIZ_ACT_NEXT;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6: act = WIZ_ACT_NEXT; ondispatch = 0; break;
      case 5: if (can_back) { act = WIZ_ACT_BACK; ondispatch = 0; } break;
      case 4: act = WIZ_ACT_QUIT; ondispatch = 0; break;
      case 7: act = WIZ_ACT_REDRAW; ondispatch = 0; break;
    }
  }

  int cnt = accheck_itemcount(chk1);
  char ppath[512];
  if (prop && prop[0]) snprintf(ppath, sizeof(ppath), "%s/%s", AROMA_TMP, prop);
  for (int i = 0; i < cnt && i < vis_cnt; i++) {
    if (accheck_isgroup(chk1, i)) continue;
    const char * val = accheck_ischecked(chk1, i) ? "1" : "0";
    ani_wiz_state_set(&ctx->st, keys[i], val, 0);
    if (prop && prop[0]) {
      aui_set_prop_key(ppath, keys[i], val);
    }
  }
  aw_destroy(hWin);
  return act;
}

static int wiz_page_menubox(wiz_ctx_t * ctx, const ani_json_val_t * page,
                            const char * title, const char * subtitle, const char * icon,
                            byte can_back, byte anim_dir, char * out_jump, size_t out_jump_sz) {
  out_jump[0] = '\0';
  const char * key = ani_json_str(ani_json_obj_get(page, "key"), "menu_choice");
  const ani_json_val_t * items = ani_json_obj_get(page, "items");
  size_t icnt = ani_json_arr_len(items);
  if (icnt == 0) return WIZ_ACT_NEXT;

  char ids[WIZ_MAX_ITEMS][128];
  char titles[WIZ_MAX_ITEMS][256];
  char descs[WIZ_MAX_ITEMS][512];
  char icons[WIZ_MAX_ITEMS][128];
  char jumps[WIZ_MAX_ITEMS][128];
  int vis_cnt = 0;

  for (size_t i = 0; i < icnt && vis_cnt < WIZ_MAX_ITEMS; i++) {
    const ani_json_val_t * it = ani_json_arr_get(items, i);
    const char * cond = ani_json_str(ani_json_obj_get(it, "visible_if"), NULL);
    if (!ani_wiz_eval_cond(&ctx->st, cond)) continue;

    const char * iid = ani_json_str(ani_json_obj_get(it, "id"), NULL);
    if (!iid) iid = ani_json_str(ani_json_obj_get(it, "value"), NULL);
    snprintf(ids[vis_cnt], sizeof(ids[vis_cnt]), "%s", iid && iid[0] ? iid : "");
    if (!ids[vis_cnt][0]) snprintf(ids[vis_cnt], sizeof(ids[vis_cnt]), "%d", vis_cnt + 1);

    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(it, "title"), ids[vis_cnt]),
                        titles[vis_cnt], sizeof(titles[vis_cnt]));
    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(it, "desc"), ""),
                        descs[vis_cnt], sizeof(descs[vis_cnt]));
    snprintf(icons[vis_cnt], sizeof(icons[vis_cnt]), "%s", ani_json_str(ani_json_obj_get(it, "icon"), ""));
    snprintf(jumps[vis_cnt], sizeof(jumps[vis_cnt]), "%s", ani_json_str(ani_json_obj_get(it, "jump_to"), ""));
    vis_cnt++;
  }
  if (vis_cnt == 0) return WIZ_ACT_NEXT;

  if (a_volkey_mode()) {
    char prop_path[512];
    snprintf(prop_path, sizeof(prop_path), "%s/_wiz_menu.prop", AROMA_TMP);
    char * vargs[4 + WIZ_MAX_ITEMS * 3];
    int argc = 0;
    vargs[argc++] = (char *) title;
    vargs[argc++] = (char *) subtitle;
    vargs[argc++] = (char *) icon;
    vargs[argc++] = "_wiz_menu.prop";
    for (int i = 0; i < vis_cnt; i++) {
      vargs[argc++] = titles[i];
      vargs[argc++] = descs[i];
      vargs[argc++] = icons[i];
    }
    byte go_back = 0;
    avk_menubox(argc, vargs, prop_path, can_back, &go_back);
    if (go_back && can_back) return WIZ_ACT_BACK;
    char * sres = aui_parseprop(prop_path, "selected");
    int sel = sres ? (atoi(sres) - 1) : 0;
    if (sres) free(sres);
    if (sel < 0 || sel >= vis_cnt) sel = 0;
    ani_wiz_state_set(&ctx->st, key, ids[sel], 0);
    if (jumps[sel][0]) snprintf(out_jump, out_jump_sz, "%s", jumps[sel]);
    return WIZ_ACT_NEXT;
  }

  int chkY, chkH, btnY, bntH, pad;
  wiz_draw_page_chrome(title, subtitle, icon, &chkY, &chkH, &btnY, &bntH, &pad);

  AWINDOWP hWin = aw(&aui_win_bg);
  ACONTROLP menu1 = acmenu(hWin, 0, chkY, agw(), chkH + pad, 6);
  for (int i = 0; i < vis_cnt; i++) {
    acmenu_add(menu1, titles[i], descs[i], icons[i]);
  }
  ACONTROLP menubtn = wiz_add_nav_buttons(hWin, btnY, bntH, can_back,
                                          ani_json_str(ani_json_obj_get(page, "next_label"), acfg()->text_next));
  aw_show_ex(hWin, anim_dir, 0, menubtn);

  int act = WIZ_ACT_NEXT;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6: act = WIZ_ACT_NEXT; ondispatch = 0; break;
      case 5: if (can_back) { act = WIZ_ACT_BACK; ondispatch = 0; } break;
      case 4: act = WIZ_ACT_QUIT; ondispatch = 0; break;
      case 7: act = WIZ_ACT_REDRAW; ondispatch = 0; break;
    }
  }

  int sel = acmenu_getselectedindex(menu1);
  if (sel >= 0 && sel < vis_cnt && act == WIZ_ACT_NEXT) {
    ani_wiz_state_set(&ctx->st, key, ids[sel], 0);
    if (jumps[sel][0]) snprintf(out_jump, out_jump_sz, "%s", jumps[sel]);
  }
  aw_destroy(hWin);
  return act;
}

static int wiz_page_slider(wiz_ctx_t * ctx, const ani_json_val_t * page,
                           const char * title, const char * subtitle, const char * icon,
                           byte can_back, byte anim_dir) {
  const char * key  = ani_json_str(ani_json_obj_get(page, "key"), "slider_value");
  const char * unit = ani_json_str(ani_json_obj_get(page, "unit"), "");
  int min_v  = (int) ani_json_int(ani_json_obj_get(page, "min"), 0);
  int max_v  = (int) ani_json_int(ani_json_obj_get(page, "max"), 100);
  int step_v = (int) ani_json_int(ani_json_obj_get(page, "step"), 1);
  int init_v = (int) ani_json_int(ani_json_obj_get(page, "default"), min_v);
  const char * saved = ani_wiz_state_get(&ctx->st, key);
  if (saved && saved[0]) init_v = atoi(saved);
  if (step_v <= 0) step_v = 1;

  if (a_volkey_mode()) {
    char prop_path[512];
    snprintf(prop_path, sizeof(prop_path), "%s/_wiz_slider.prop", AROMA_TMP);
    char smin[24], smax[24], sstep[24], sinit[24];
    snprintf(smin, sizeof(smin), "%d", min_v);
    snprintf(smax, sizeof(smax), "%d", max_v);
    snprintf(sstep, sizeof(sstep), "%d", step_v);
    snprintf(sinit, sizeof(sinit), "%d", init_v);
    char * vargs[10] = { (char *) title, (char *) subtitle, (char *) icon,
                         "_wiz_slider.prop", (char *) key, smin, smax, sstep, sinit, (char *) unit };
    byte go_back = 0;
    avk_slider(10, vargs, prop_path, can_back, &go_back);
    if (go_back && can_back) return WIZ_ACT_BACK;
    char * v = aui_parseprop(prop_path, (char *) key);
    if (v) {
      ani_wiz_state_set(&ctx->st, key, v, 0);
      free(v);
    }
    return WIZ_ACT_NEXT;
  }

  int chkY, chkH, btnY, bntH, pad;
  wiz_draw_page_chrome(title, subtitle, icon, &chkY, &chkH, &btnY, &bntH, &pad);

  AWINDOWP hWin = aw(&aui_win_bg);
  int slH = agdp() * 68;
  int slY = chkY + (chkH - slH) / 2;
  if (slY < chkY) slY = chkY;
  ACONTROLP sl = acslider(hWin, pad, slY, agw() - (pad * 2), slH, min_v, max_v, step_v, init_v, unit);
  ACONTROLP menubtn = wiz_add_nav_buttons(hWin, btnY, bntH, can_back,
                                          ani_json_str(ani_json_obj_get(page, "next_label"), acfg()->text_next));
  aw_show_ex(hWin, anim_dir, 0, menubtn);

  int act = WIZ_ACT_NEXT;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6: act = WIZ_ACT_NEXT; ondispatch = 0; break;
      case 5: if (can_back) { act = WIZ_ACT_BACK; ondispatch = 0; } break;
      case 4: act = WIZ_ACT_QUIT; ondispatch = 0; break;
      case 7: act = WIZ_ACT_REDRAW; ondispatch = 0; break;
    }
  }

  char vbuf[32];
  snprintf(vbuf, sizeof(vbuf), "%d", acslider_getvalue(sl));
  ani_wiz_state_set(&ctx->st, key, vbuf, 0);
  aw_destroy(hWin);
  return act;
}

static int wiz_page_input(wiz_ctx_t * ctx, const ani_json_val_t * page,
                          const char * title, const char * subtitle, byte can_back) {
  const char * key = ani_json_str(ani_json_obj_get(page, "key"), "input_value");
  int max_len      = (int) ani_json_int(ani_json_obj_get(page, "max_len"), 128);
  int required     = ani_json_bool(ani_json_obj_get(page, "required"), 0);
  char initial[256];
  const char * cur = ani_wiz_state_get(&ctx->st, key);
  if (cur && cur[0]) {
    snprintf(initial, sizeof(initial), "%s", cur);
  } else {
    ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(page, "default"), ""),
                        initial, sizeof(initial));
  }

  if (a_volkey_mode()) {
    char prop_path[512];
    snprintf(prop_path, sizeof(prop_path), "%s/_wiz_input.prop", AROMA_TMP);
    char smax[16];
    snprintf(smax, sizeof(smax), "%d", max_len);
    char * vargs[7] = { (char *) title, (char *) subtitle, "_wiz_input.prop",
                        (char *) key, initial, smax, (char *) "" };
    char out_val[512];
    out_val[0] = '\0';
    byte go_back = 0;
    avk_inputbox(6, vargs, prop_path, can_back, &go_back, out_val, sizeof(out_val));
    if (go_back && can_back) return WIZ_ACT_BACK;
    ani_wiz_state_set(&ctx->st, key, out_val, 0);
    return WIZ_ACT_NEXT;
  }

  aui_sync_theme_and_font();
  aui_setbg((char *) title);
  ag_draw(NULL, &aui_win_bg, 0, 0);
  ag_sync();

  char out_buf[512];
  memset(out_buf, 0, sizeof(out_buf));
  byte ok = afm_input_dialog_ex(NULL, title, subtitle, initial, out_buf, sizeof(out_buf), max_len);
  if (!ok) {
    return can_back ? WIZ_ACT_BACK : WIZ_ACT_NEXT;
  }
  if (required && out_buf[0] == '\0') {
    aw_alert(NULL, (char *) title, "A value is required for this step.", "@alert", acfg()->text_ok);
    return WIZ_ACT_REDRAW;
  }
  ani_wiz_state_set(&ctx->st, key, out_buf, 0);
  return WIZ_ACT_NEXT;
}

static int wiz_page_summary(wiz_ctx_t * ctx, const ani_json_val_t * page,
                            const char * title, const char * subtitle, const char * icon,
                            byte can_back, byte anim_dir) {
  char * body = (char *) calloc(1, 16384);
  if (!body) return WIZ_ACT_NEXT;

  size_t cur = 0;
  const ani_json_val_t * keys = ani_json_obj_get(page, "keys");
  if (keys && keys->type == ANI_JSON_ARRAY && ani_json_arr_len(keys) > 0) {
    size_t n = ani_json_arr_len(keys);
    for (size_t i = 0; i < n && cur + 128 < 16384; i++) {
      const char * k = ani_json_str(ani_json_arr_get(keys, i), NULL);
      if (!k || !k[0]) continue;
      const char * v = ani_wiz_state_get(&ctx->st, k);
      if (strstr(k, "password") || strstr(k, "secret") || strstr(k, "superkey")) {
        cur += (size_t) snprintf(body + cur, 16384 - cur, "  • %s: <i>(masked)</i>\n", k);
      } else {
        cur += (size_t) snprintf(body + cur, 16384 - cur, "  • %s: <b>%s</b>\n", k, (v && v[0]) ? v : "(empty)");
      }
    }
  } else {
    cur += (size_t) snprintf(body + cur, 16384 - cur, "<b>Selected Configuration</b>\n\n");
    int shown = 0;
    for (size_t i = 0; i < ctx->st.count && cur + 128 < 16384; i++) {
      if (ctx->st.entries[i].is_internal) continue;
      const char * k = ctx->st.entries[i].key;
      const char * v = ctx->st.entries[i].val;
      if (strstr(k, "password") || strstr(k, "secret") || strstr(k, "superkey")) {
        cur += (size_t) snprintf(body + cur, 16384 - cur, "  • %s: <i>(masked)</i>\n", k);
      } else {
        cur += (size_t) snprintf(body + cur, 16384 - cur, "  • %s: <b>%s</b>\n", k, (v && v[0]) ? v : "(empty)");
      }
      shown++;
    }
    if (!shown) {
      cur += (size_t) snprintf(body + cur, 16384 - cur, "<i>No custom options modified yet.</i>\n");
    }
  }

  const char * next_lbl = ani_json_str(ani_json_obj_get(page, "next_label"), acfg()->text_next);

  if (a_volkey_mode()) {
    byte go_back = 0;
    avk_summary(title, subtitle, body, can_back, &go_back);
    free(body);
    return (go_back && can_back) ? WIZ_ACT_BACK : WIZ_ACT_NEXT;
  }

  int chkY, chkH, btnY, bntH, pad;
  wiz_draw_page_chrome(title, subtitle, icon, &chkY, &chkH, &btnY, &bntH, &pad);

  AWINDOWP hWin = aw(&aui_win_bg);
  actext(hWin, pad, chkY, agw() - (pad * 2), chkH, body, 0);
  ACONTROLP menubtn = wiz_add_nav_buttons(hWin, btnY, bntH, can_back, next_lbl);
  aw_show_ex(hWin, anim_dir, 0, menubtn);

  int act = WIZ_ACT_NEXT;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6: act = WIZ_ACT_NEXT; ondispatch = 0; break;
      case 5: if (can_back) { act = WIZ_ACT_BACK; ondispatch = 0; } break;
      case 4: act = WIZ_ACT_QUIT; ondispatch = 0; break;
      case 7: act = WIZ_ACT_REDRAW; ondispatch = 0; break;
    }
  }
  aw_destroy(hWin);
  free(body);
  return act;
}

static int wiz_page_install(wiz_ctx_t * ctx, const ani_json_val_t * page,
                            const char * title, const char * subtitle, const char * icon) {
  wiz_flush_outputs(ctx);

  char finish_text[512];
  ani_wiz_interpolate(&ctx->st, ani_json_str(ani_json_obj_get(page, "finish_text"), subtitle),
                      finish_text, sizeof(finish_text));

  if (a_volkey_mode() || a_config_only_mode()) {
    if (!a_volkey_mode()) ani_audio_play("ok");
    int vk_ret = avk_run_install(title, subtitle);
    ctx->installed = 1;
    char rb[32];
    snprintf(rb, sizeof(rb), "%d", vk_ret);
    ani_wiz_state_set(&ctx->st, "install_status", rb, 1);
    return a_volkey_install_stopped() ? WIZ_ACT_QUIT : WIZ_ACT_NEXT;
  }

  aui_sync_theme_and_font();
  aui_setbg((char *) title);

  int pad  = agdp() * 4;
  int chkW = agw() - (pad * 2);
  int bntH = agdp() * 20;
  int chkH = agh() - (aui_minY + bntH + (pad * 4));
  int chkY = aui_minY + pad;
  int btnY = chkY + chkH + (pad * 2);

  PNGCANVAS ap;
  byte imgE = 0;
  int imgA = 0, imgW = 0, imgH = 0;
  int tifX = pad * 2, imgX = pad;
  int tifY = chkY, imgY = chkY;

  if (icon && icon[0] && apng_load(&ap, (char *) icon)) {
    imgE = 1;
    imgW = min(ap.w, agdp() * 30);
    imgH = min(ap.h, agdp() * 30);
    imgA = imgW;
    tifX += imgA;
  }

  int txtH  = ag_txtheight(chkW - ((pad * 2) + imgA), subtitle, 0);
  int txtFH = ag_txtheight(chkW - ((pad * 2) + imgA), finish_text, 0);
  int tifFY = tifY;

  if (imgE) {
    if (txtH < imgH)  { tifY  += (imgH - txtH) / 2;  txtH  = imgH; }
    if (txtFH < imgH) { tifFY += (imgH - txtFH) / 2; txtFH = imgH; }
    apng_stretch(&aui_win_bg, &ap, imgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }

  CANVAS cvf;
  ag_canvas(&cvf, agw(), (txtFH > txtH) ? txtFH : txtH);
  ag_draw_ex(&cvf, &aui_win_bg, 0, 0, 0, imgY, agw(), cvf.h);
  ag_textf(&cvf, chkW - ((pad * 2) + imgA), tifX + 1, tifFY + 1 - imgY, finish_text, acfg()->winbg, 0);
  ag_text (&cvf, chkW - ((pad * 2) + imgA), tifX,     tifFY - imgY,     finish_text, acfg()->winfg, 0);
  ag_textf(&aui_win_bg, chkW - ((pad * 2) + imgA), tifX + 1, tifY + 1, subtitle, acfg()->winbg, 0);
  ag_text (&aui_win_bg, chkW - ((pad * 2) + imgA), tifX,     tifY,     subtitle, acfg()->winfg, 0);

  int chkFY = chkY + (txtFH + pad);
  int chkFH = chkH - (txtFH + pad);
  chkY += txtH + pad;
  chkH -= txtH + pad;

  int ret_status = aroma_start_install(
    &aui_win_bg,
    0, chkY, chkW + (pad * 2), chkH + pad,
    pad, btnY, chkW, bntH,
    &cvf, imgY, chkFY, chkFH + pad
  );
  ag_ccanvas(&cvf);
  ctx->installed = 1;

  char rb[32];
  snprintf(rb, sizeof(rb), "%d", ret_status);
  ani_wiz_state_set(&ctx->st, "install_status", rb, 1);
  return WIZ_ACT_NEXT;
}

/* ======================== Main Declarative Runner ======================== */

static byte wiz_execute_doc(const ani_json_val_t * root) {
  if (!root || root->type != ANI_JSON_OBJECT) return 0;

  const ani_json_val_t * pages = ani_json_obj_get(root, "pages");
  size_t page_cnt = ani_json_arr_len(pages);
  if (page_cnt == 0) {
    LOGS("ani-wizard.json has no pages[] entries\n");
    return 0;
  }

  wiz_ctx_t ctx;
  memset(&ctx, 0, sizeof(ctx));
  ani_wiz_state_init(&ctx.st);

  wiz_seed_builtins(&ctx);
  wiz_apply_header_config(&ctx, root);

  int history[WIZ_MAX_HISTORY];
  int hist_pos = 0;
  int cur_idx  = 0;
  byte anim_dir = aui_map_transition(5);

  while (cur_idx >= 0 && cur_idx < (int) page_cnt) {
    const ani_json_val_t * page = ani_json_arr_get(pages, (size_t) cur_idx);
    if (!page || page->type != ANI_JSON_OBJECT) {
      cur_idx++;
      continue;
    }

    const char * cond = ani_json_str(ani_json_obj_get(page, "visible_if"), NULL);
    if (!ani_wiz_eval_cond(&ctx.st, cond)) {
      cur_idx++;
      continue;
    }

    const char * type = ani_json_str(ani_json_obj_get(page, "type"), "viewbox");
    char title[256], subtitle[1024];
    ani_wiz_interpolate(&ctx.st, ani_json_str(ani_json_obj_get(page, "title"), acfg()->rom_name),
                        title, sizeof(title));
    const char * sub_raw = ani_json_str(ani_json_obj_get(page, "subtitle"), NULL);
    if (!sub_raw) sub_raw = ani_json_str(ani_json_obj_get(page, "desc"), "");
    ani_wiz_interpolate(&ctx.st, sub_raw, subtitle, sizeof(subtitle));

    const char * def_icon = "@default";
    if (strcmp(type, "welcome") == 0 || strcmp(type, "viewbox") == 0) def_icon = "@welcome";
    else if (strcmp(type, "install") == 0)                           def_icon = "@install";
    else if (strcmp(type, "summary") == 0)                           def_icon = "@info";
    else if (strcmp(type, "selectbox") == 0 || strcmp(type, "radio") == 0) def_icon = "@customize";
    else if (strcmp(type, "checkbox") == 0)                          def_icon = "@apps";
    else if (strcmp(type, "menubox") == 0)                           def_icon = "@personalize";
    const char * icon = ani_json_str(ani_json_obj_get(page, "icon"), def_icon);

    byte can_back = (hist_pos > 0 && !ctx.installed) ? 1 : 0;
    char jump_id[128];
    jump_id[0] = '\0';

    int act = WIZ_ACT_NEXT;
    if (strcmp(type, "welcome") == 0 || strcmp(type, "viewbox") == 0) {
      act = wiz_page_view_or_text(&ctx, page, title, subtitle, icon, can_back, anim_dir, 0);
    } else if (strcmp(type, "textbox") == 0 || strcmp(type, "agreebox") == 0) {
      act = wiz_page_view_or_text(&ctx, page, title, subtitle, icon, can_back, anim_dir, 1);
    } else if (strcmp(type, "selectbox") == 0 || strcmp(type, "radio") == 0) {
      act = wiz_page_selectbox(&ctx, page, title, subtitle, icon, can_back, anim_dir);
    } else if (strcmp(type, "checkbox") == 0) {
      act = wiz_page_checkbox(&ctx, page, title, subtitle, icon, can_back, anim_dir);
    } else if (strcmp(type, "menubox") == 0) {
      act = wiz_page_menubox(&ctx, page, title, subtitle, icon, can_back, anim_dir, jump_id, sizeof(jump_id));
    } else if (strcmp(type, "slider") == 0) {
      act = wiz_page_slider(&ctx, page, title, subtitle, icon, can_back, anim_dir);
    } else if (strcmp(type, "input") == 0 || strcmp(type, "inputbox") == 0) {
      act = wiz_page_input(&ctx, page, title, subtitle, can_back);
    } else if (strcmp(type, "summary") == 0) {
      act = wiz_page_summary(&ctx, page, title, subtitle, icon, can_back, anim_dir);
    } else if (strcmp(type, "install") == 0) {
      act = wiz_page_install(&ctx, page, title, subtitle, icon);
    } else if (strcmp(type, "alert") == 0) {
      if (a_volkey_mode()) {
        char * vargs[3] = { title, subtitle, (char *) icon };
        avk_alert(3, vargs);
      } else {
        aw_alert(NULL, title, subtitle, (char *) icon, acfg()->text_ok);
      }
      act = WIZ_ACT_NEXT;
    } else if (strcmp(type, "confirm") == 0) {
      byte yes = 0;
      if (a_volkey_mode()) {
        char * vargs[3] = { title, subtitle, (char *) icon };
        yes = avk_confirm(3, vargs);
      } else {
        yes = aw_confirm(NULL, title, subtitle, (char *) icon, acfg()->text_yes, acfg()->text_no);
      }
      act = yes ? WIZ_ACT_NEXT : (can_back ? WIZ_ACT_BACK : WIZ_ACT_QUIT);
    } else if (strcmp(type, "filemanager") == 0) {
      if (!a_volkey_mode()) {
        const char * start_p = ani_json_str(ani_json_obj_get(page, "path"), "/");
        afm_run(NULL, start_p);
      }
      act = WIZ_ACT_NEXT;
    } else if (strcmp(type, "reboot") == 0) {
      const char * target = ani_json_str(ani_json_obj_get(page, "target"), "");
      a_reboot(1, (char *) (target ? target : ""));
      act = WIZ_ACT_QUIT;
    } else {
      LOGS("ani-wizard: unknown page type '%s', skipping\n", type);
      act = WIZ_ACT_NEXT;
    }

    if (act == WIZ_ACT_REDRAW) {
      anim_dir = 4;
      continue;
    }
    if (act == WIZ_ACT_QUIT) {
      break;
    }
    if (act == WIZ_ACT_BACK) {
      if (hist_pos > 0) {
        cur_idx  = history[--hist_pos];
        anim_dir = aui_map_transition(3);
      }
      continue;
    }

    /* WIZ_ACT_NEXT */
    if (hist_pos < WIZ_MAX_HISTORY) {
      history[hist_pos++] = cur_idx;
    }
    wiz_flush_outputs(&ctx);

    if (jump_id[0] == '\0') {
      const char * explicit_next = ani_json_str(ani_json_obj_get(page, "next"), NULL);
      if (explicit_next && explicit_next[0]) {
        snprintf(jump_id, sizeof(jump_id), "%s", explicit_next);
      }
    }
    if (jump_id[0]) {
      int target_idx = wiz_find_page_by_id(pages, jump_id);
      if (target_idx >= 0) {
        cur_idx = target_idx;
      } else {
        cur_idx++;
      }
    } else {
      cur_idx++;
    }
    anim_dir = aui_map_transition(2);
  }

  wiz_flush_outputs(&ctx);
  ani_wiz_state_free(&ctx.st);
  return 1;
}

byte aui_wizard_run_zip(const char * zpath) {
  if (!zpath || !zpath[0]) return 0;

  AZMEM mem;
  if (!az_readmem(&mem, zpath, 1)) {
    return 0;
  }

  ani_json_err_t err;
  ani_json_val_t * root = ani_json_parse((const char *) mem.data, (size_t) mem.sz, &err);
  free(mem.data);

  if (!root) {
    if (a_volkey_mode()) {
      avk_printf("ERROR!!! %s line %d col %d: %s", zpath, err.line, err.col, err.msg);
    } else {
      vibrate(50);
      fprintf(apipe(), "ui_print ERROR!!! %s line %d col %d: %s\nui_print\n",
              zpath, err.line, err.col, err.msg);
    }
    return 0;
  }

  byte ok = wiz_execute_doc(root);
  ani_json_free(root);
  return ok;
}

Value * AROMA_WIZARD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (json_path_in_zip), got %d", name, argc);
  }
  _INITARGS();
  char zpath[256];
  snprintf(zpath, sizeof(zpath), "%s", args[0]);
  _FREEARGS();

  byte ok = aui_wizard_run_zip(zpath);
  return StringValue(strdup(ok ? "1" : "0"));
}
