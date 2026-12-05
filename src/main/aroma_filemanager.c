/*
 * Copyright (C) 2026 Miustone (AROMA-Next-Installer)
 * Based on AROMA Installer / AROMA Filemanager (C) 2011-2013 Ahmad Amarullah
 *
 * AROMA-Next Integrated File Manager & Root Module Manager — Main UI Loop
 */
#include "../anf/anf_internal.h"

byte afm_active       = 0;
byte afm_show_hidden  = 0;
byte afm_clip_mode    = AFM_CLIP_NONE;
char afm_clip_path[AFM_PATH_MAX] = {0};
char afm_clip_name[256]          = {0};

byte afm_is_active(void) {
  return afm_active;
}

byte afm_run(AWINDOWP parent, const char * start_path) {
  if (afm_active) {
    return 0;
  }
  afm_active = 1;
  aui_sync_theme_and_font();

  byte view_mode = AFM_VIEW_MODULES;
  byte prev_view_mode = AFM_VIEW_MODULES;
  char cur_path[AFM_PATH_MAX];
  afm_detect_storage_path(cur_path, sizeof(cur_path));

  if (start_path != NULL && start_path[0] != '\0') {
    if (strcmp(start_path, "modules") == 0) {
      view_mode = AFM_VIEW_MODULES;
    }
    else if (afm_dir_exists(start_path)) {
      view_mode = AFM_VIEW_FILES;
      snprintf(cur_path, sizeof(cur_path), "%s", start_path);
    }
  }
  else if (!afm_dir_exists("/data/adb/modules")) {
    view_mode = AFM_VIEW_FILES;
  }

  AFM_ENTRY  * entries = (AFM_ENTRY *) calloc(AFM_MAX_ENTRIES, sizeof(AFM_ENTRY));
  AFM_MODULE * mods    = (AFM_MODULE *) calloc(256, sizeof(AFM_MODULE));
  if (!entries || !mods) {
    free(entries);
    free(mods);
    afm_active = 0;
    return 0;
  }

  byte running = 1;
  byte first_draw = 1;

  while (running) {
    aui_sync_theme_and_font();

    int pad   = agdp() * 2;
    int m3    = aui_is_m3();
    int sbH   = aui_statusbar_height();
    int capH  = ag_fontheight(1) + (pad * 2);
    int barH  = agdp() * 19;
    int indH  = m3 ? 0 : (agdp() * 3);
    int subH  = ag_fontheight(0) + (pad * (m3 ? 3 : 2));
    int navH  = agdp() * 24;
    int tbY   = sbH + capH + (pad / 2);
    int indY  = tbY + barH + (agdp() > 1 ? agdp() : 1);
    int subY  = m3 ? (tbY + barH + (agdp() * 3)) : (indY + indH + (pad / 2));
    int listY = subY + subH + (m3 ? (agdp() * 2) : 0);
    int listH = agh() - listY - navH;

    int active_tab = 2; /* 0 = Modules, 1 = Storage, 2 = System, 3 = Tools */
    if (view_mode == AFM_VIEW_MODULES) {
      active_tab = 0;
    }
    else if (view_mode == AFM_VIEW_TOOLS) {
      active_tab = 3;
    }
    else if (view_mode == AFM_VIEW_SYSTEM) {
      active_tab = 2;
    }
    else if (strncmp(cur_path, "/sdcard", 7) == 0 ||
             strncmp(cur_path, "/storage", 8) == 0 ||
             strncmp(cur_path, "/data/media", 11) == 0) {
      active_tab = 1;
    }

    CANVAS bg;
    ag_canvas(&bg, agw(), agh());
    ag_rect(&bg, 0, 0, agw(), agh(), acfg()->winbg);
    if (!atheme_id_draw(0, &bg, 0, 0, agw(), agh())) {
      ag_roundgrad(&bg, 0, 0, agw(), agh(), acfg()->winbg, acfg()->winbg_g, 0);
    }
    /* Slim Top Status Bar (Clock | Punch-hole Safe Gap | Slot + Battery) */
    aui_draw_statusbar(&bg, sbH);
    if (!atheme_id_draw(1, &bg, 0, sbH, agw(), capH)) {
      ag_roundgrad_ex(&bg, 0, sbH, agw(), capH, acfg()->titlebg, acfg()->titlebg_g, 0, 0, 0, 0, 0);
    }
    if (!atheme_id_draw(2, &bg, 0, agh() - navH, agw(), navH)) {
      ag_roundgrad_ex(&bg, 0, agh() - navH, agw(), navH, acfg()->navbg, acfg()->navbg_g, 0, 0, 0, 1, 1);
    }

    char title[128];
    char sub[320];
    char mp[256], fs[64];
    char slot[16] = {0};
    aui_get_slot_suffix(slot, sizeof(slot));
    const char * slot_txt = (strcmp(slot, "_a") == 0) ? "Slot A" :
                            ((strcmp(slot, "_b") == 0) ? "Slot B" : "");
    snprintf(title, sizeof(title), "AROMA-Next-Filemanager");

    if (view_mode == AFM_VIEW_MODULES) {
      byte rw = afm_mount_info("/data/adb/modules", mp, sizeof(mp), fs, sizeof(fs));
      if (afm_dir_exists("/data/adb/modules")) {
        snprintf(sub, sizeof(sub), "Modules • /data/adb/modules [%s]", rw ? "RW" : "RO");
      }
      else {
        snprintf(sub, sizeof(sub), "Modules • /data/adb/modules not found (or /data encrypted)");
      }
    }
    else if (view_mode == AFM_VIEW_SYSTEM) {
      snprintf(sub, sizeof(sub), "System & Root Partitions%s%s • Tap a partition",
               slot_txt[0] ? " • " : "", slot_txt);
    }
    else if (view_mode == AFM_VIEW_TOOLS) {
      if (prev_view_mode == AFM_VIEW_FILES) {
        byte rw = afm_mount_info(cur_path, mp, sizeof(mp), fs, sizeof(fs));
        snprintf(sub, sizeof(sub), "Tools%s%s • %s [%s • %s]",
                 slot_txt[0] ? " • " : "", slot_txt, cur_path, rw ? "RW" : "RO", fs);
      }
      else {
        snprintf(sub, sizeof(sub), "Tools%s%s • Bootloop-Saver, Reboot & Diagnostics",
                 slot_txt[0] ? " • " : "", slot_txt);
      }
    }
    else {
      byte rw = afm_mount_info(cur_path, mp, sizeof(mp), fs, sizeof(fs));
      if (afm_clip_mode != AFM_CLIP_NONE) {
        snprintf(sub, sizeof(sub), "%s [%s] • %s: %s",
                 cur_path, rw ? "RW" : "RO",
                 (afm_clip_mode == AFM_CLIP_COPY) ? "COPY" : "CUT",
                 afm_clip_name);
      }
      else {
        snprintf(sub, sizeof(sub), "%s [%s • %s]", cur_path, rw ? "RW" : "RO", fs);
      }
    }

    int titW = ag_txtwidth(title, 1);
    if (!m3) {
      ag_textf(&bg, titW, (agw() - titW) / 2 + 1, sbH + pad + 1, title, acfg()->titlebg_g, 1);
    }
    ag_text(&bg, titW, (agw() - titW) / 2, sbH + pad, title, acfg()->titlefg, 1);

    /* Top Tab Grid: align outer edges with card margin (agdp() * 4) on Material 3 */
    int sideM = m3 ? (agdp() * 4) : pad;
    int tbGap = pad;
    int tbW   = (agw() - (sideM * 2) - (tbGap * 3)) / 4;

    if (!m3) {
      /* Classic themes keep the underline indicator below active tab */
      int actX = sideM + active_tab * (tbW + tbGap);
      color ind_col = (acfg()->selectbg != acfg()->winbg) ? acfg()->selectbg : acfg()->titlefg;
      color ind_col_g = (acfg()->selectbg_g != acfg()->winbg) ? acfg()->selectbg_g : ind_col;
      ag_roundgrad(&bg, actX, indY, tbW, indH, ind_col, ind_col_g, agdp());
    }

    /* Status / path bar */
    if (m3) {
      int cardW = agw() - (sideM * 2);
      int pillR = agdp() * 6;
      ag_roundgrad(&bg, sideM, subY, cardW, subH, acfg()->border, acfg()->border, pillR);
      ag_roundgrad(&bg, sideM + 1, subY + 1, cardW - 2, subH - 2, acfg()->dialogbg, acfg()->dialogbg, max(pillR - 1, 1));
      int txtY = subY + ((subH - ag_fontheight(0)) / 2);
      ag_text(&bg, cardW - (agdp() * 8), sideM + (agdp() * 4), txtY, sub, acfg()->controlfg, 0);
    }
    else {
      ag_rect(&bg, 0, subY, agw(), subH, acfg()->controlbg);
      ag_text(&bg, agw() - (pad * 2), pad, subY + pad, sub, acfg()->controlfg, 0);
    }

    AWINDOWP hWin = aw(&bg);

    /* Quick-Access Top Bar: Modules | Storage | System | Tools */
    ACONTROLP btn_mod = acbutton(hWin, sideM,                     tbY, tbW, barH, (active_tab == 0) ? "<b>Modules</b>" : "Modules", 0, 21);
    ACONTROLP btn_sto = acbutton(hWin, sideM + (tbW + tbGap),     tbY, tbW, barH, (active_tab == 1) ? "<b>Storage</b>" : "Storage", 0, 22);
    ACONTROLP btn_sys = acbutton(hWin, sideM + (tbW + tbGap) * 2, tbY, tbW, barH, (active_tab == 2) ? "<b>System</b>"  : "System",  0, 23);
    ACONTROLP btn_tls = acbutton(hWin, sideM + (tbW + tbGap) * 3, tbY, tbW, barH, (active_tab == 3) ? "<b>Tools</b>"   : "Tools",   0, 24);
    ACONTROLP active_tab_btn = (active_tab == 0) ? btn_mod :
                               (active_tab == 1) ? btn_sto :
                               (active_tab == 2) ? btn_sys : btn_tls;

    ACONTROLP menu = acmenu(hWin, 0, listY, agw(), listH, 10);
    int mod_cnt = 0;
    int ent_cnt = 0;
    const char * sys_paths[16];
    int sys_cnt = 0;
    int tool_codes[24];
    int tool_cnt = 0;
    int i;

    if (view_mode == AFM_VIEW_MODULES) {
      mod_cnt = afm_scan_modules(mods, 256);
      if (mod_cnt == 0) {
        acmenu_add(menu, "No Root Modules Found",
                   "Tap Storage or System above to browse files, or decrypt /data first.", "");
      }
      else {
        for (i = 0; i < mod_cnt; i++) {
          const char * status = "ACTIVE";
          if (mods[i].remove_flag) status = "REMOVE PENDING";
          else if (mods[i].disabled) status = "DISABLED";
          else if (mods[i].update_flag) status = "UPDATE PENDING";

          char mtitle[256];
          char mdesc[320];
          if (mods[i].version[0]) {
            snprintf(mtitle, sizeof(mtitle), "[%s] %s (%s)", status, mods[i].name, mods[i].version);
          }
          else {
            snprintf(mtitle, sizeof(mtitle), "[%s] %s", status, mods[i].name);
          }
          snprintf(mdesc, sizeof(mdesc), "ID: %s%s%s",
                   mods[i].id,
                   mods[i].author[0] ? " • by " : "",
                   mods[i].author);
          const char * micon = (mods[i].remove_flag || mods[i].disabled) ? "@alert" : "@apps";
          acmenu_add(menu, mtitle, mdesc, (char *) micon);
        }
      }
    }
    else if (view_mode == AFM_VIEW_SYSTEM) {
      static const char * candidates[] = {
        "/", "/system", "/system_root", "/vendor", "/product",
        "/system_ext", "/odm", "/data", "/data/adb", "/cache",
        "/persist", "/metadata", "/tmp", NULL
      };
      for (i = 0; candidates[i] != NULL && sys_cnt < 16; i++) {
        if (!afm_dir_exists(candidates[i])) continue;
        char pmp[256], pfs[64], pdesc[256];
        byte prw = afm_mount_info(candidates[i], pmp, sizeof(pmp), pfs, sizeof(pfs));
        snprintf(pdesc, sizeof(pdesc), "[%s] %s • mount: %s", prw ? "RW" : "RO", pfs, pmp);
        sys_paths[sys_cnt++] = candidates[i];
        acmenu_add(menu, (char *) candidates[i], pdesc, "");
      }
    }
    else if (view_mode == AFM_VIEW_TOOLS) {
      byte from_files = (prev_view_mode == AFM_VIEW_FILES) ? 1 : 0;
      if (from_files) {
        ent_cnt = afm_scan_dir(cur_path, entries, AFM_MAX_ENTRIES);
      }
      if (from_files && afm_clip_mode != AFM_CLIP_NONE) {
        acmenu_add(menu,
                   (afm_clip_mode == AFM_CLIP_COPY) ? "Paste Here (Copy)" : "Paste Here (Move)",
                   afm_clip_path, "");
        tool_codes[tool_cnt++] = 1;
      }
      if (from_files) {
        acmenu_add(menu, "New Folder", "Create a new directory in current folder", "");
        tool_codes[tool_cnt++] = 2;

        acmenu_add(menu, "New Text File", "Create and open a new file in text editor", "");
        tool_codes[tool_cnt++] = 3;

        if (ent_cnt > 0) {
          acmenu_add(menu, "Folder / Item Actions...",
                     "Copy, Move, Rename, Chmod or Delete any folder/file here", "");
          tool_codes[tool_cnt++] = 4;
        }
      }
      acmenu_add(menu, "Bootloop-Saver: Disable ALL Modules",
                 "Emergency Safe Mode — disables every module in /data/adb/modules", "@alert");
      tool_codes[tool_cnt++] = 9;

      acmenu_add(menu, "Re-Enable ALL Modules",
                 "Remove disable flag from all Magisk/KSU/APatch modules", "@confirm");
      tool_codes[tool_cnt++] = 10;

      acmenu_add(menu, "Quick Reboot...",
                 "Reboot to System, Recovery, Bootloader, or Fastbootd", "@update");
      tool_codes[tool_cnt++] = 11;

      acmenu_add(menu, "Log Viewer & Exporter...",
                 "View recovery.log, live dmesg & pstore crash logs with ERROR/WARN highlighting", "@agreement");
      tool_codes[tool_cnt++] = 14;

      acmenu_add(menu, "Partition / Slot Info & Boot Backup...",
                 "Inspect A/B slots, free storage & 1-tap raw boot / init_boot / dtbo backup", "@install");
      tool_codes[tool_cnt++] = 15;

      acmenu_add(menu, "Network / USB-C LAN Status",
                 "Probe USB-C Ethernet adapter, request DHCP & test internet reachability", "@info");
      tool_codes[tool_cnt++] = 16;

      acmenu_add(menu, "Backup Recovery Log",
                 "Save /tmp/recovery.log to /sdcard/AROMA-Next-recovery.log", "@agreement");
      tool_codes[tool_cnt++] = 12;

      acmenu_add(menu, "Export Hardware Diagnostic Report",
                 "Save Display, Input, Slot & Mounts to /sdcard/AROMA-Next-Diagnostics.txt", "@info");
      tool_codes[tool_cnt++] = 13;

      acmenu_add(menu,
                 afm_show_hidden ? "Hide Hidden Files (.dotfiles)" : "Show Hidden Files (.dotfiles)",
                 "Toggle visibility of hidden entries", "");
      tool_codes[tool_cnt++] = 5;

      acmenu_add(menu, "Remount Partition RW",
                 "Try remounting current mountpoint read-write (if supported)", "");
      tool_codes[tool_cnt++] = 6;

      acmenu_add(menu, "Go to Path...", "Enter any custom directory path", "");
      tool_codes[tool_cnt++] = 7;

      acmenu_add(menu, "Refresh", "Rescan current view", "");
      tool_codes[tool_cnt++] = 8;
    }
    else {
      ent_cnt = afm_scan_dir(cur_path, entries, AFM_MAX_ENTRIES);
      if (ent_cnt == 0) {
        acmenu_add(menu, "(Empty or Unreadable Directory)", cur_path, "");
      }
      else {
        for (i = 0; i < ent_cnt; i++) {
          char etitle[300];
          char edesc[256];
          if (entries[i].is_parent) {
            snprintf(etitle, sizeof(etitle), "..");
            snprintf(edesc, sizeof(edesc), "Parent Directory");
          }
          else if (entries[i].is_dir) {
            char mbuf[32];
            afm_format_mode(entries[i].mode, mbuf, sizeof(mbuf));
            snprintf(etitle, sizeof(etitle), "[DIR] %s", entries[i].name);
            snprintf(edesc, sizeof(edesc), "%s%s", entries[i].is_link ? "Symlink Dir • " : "Folder • ", mbuf);
          }
          else {
            char szbuf[32], mbuf[32];
            afm_format_size(entries[i].size, szbuf, sizeof(szbuf));
            afm_format_mode(entries[i].mode, mbuf, sizeof(mbuf));
            snprintf(etitle, sizeof(etitle), "%s", entries[i].name);
            snprintf(edesc, sizeof(edesc), "%s%s • %s",
                     entries[i].is_link ? "Symlink • " : "", szbuf, mbuf);
          }
          acmenu_add(menu, etitle, edesc, entries[i].is_parent ? "@back" : "");
        }
      }
    }

    /* Bottom Navigation Bar: 1:1 matched to AROMA-Next-Installer (Back/Up | Vertical 3-Dot Menu | Exit) */
    int nHeight = navH;
    int nLeft = 0, nWidth = 0;
    aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
    int nY      = agh() - navH;
    imgbtn(hWin, nLeft, nY, nWidth, nHeight, aui_back_icon(),
           (view_mode == AFM_VIEW_FILES && strcmp(cur_path, "/") != 0) ? "Up" : acfg()->text_back, 4, 5);
    imgbtn(hWin, nLeft + nWidth, nY, nHeight, nHeight, aui_menu_icon(), NULL, 4, 200);
    imgbtn(hWin, nLeft + nWidth + nHeight, nY, nWidth, nHeight, aui_next_icon(), "Exit", 5, 4);

    aw_show_ex(hWin, first_draw ? 5 : 4, 0, active_tab_btn);
    first_draw = 0;

    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);

    if (m == 21) {
      view_mode = AFM_VIEW_MODULES;
    }
    else if (m == 22) {
      view_mode = AFM_VIEW_FILES;
      afm_detect_storage_path(cur_path, sizeof(cur_path));
    }
    else if (m == 23) {
      view_mode = AFM_VIEW_SYSTEM;
    }
    else if (m == 24) {
      if (view_mode == AFM_VIEW_TOOLS) {
        view_mode = prev_view_mode;
      }
      else {
        prev_view_mode = view_mode;
        view_mode = AFM_VIEW_TOOLS;
      }
    }
    else if (m == 10) {
      int sel = acmenu_getselectedindex(menu);
      if (view_mode == AFM_VIEW_MODULES) {
        if (sel >= 0 && sel < mod_cnt) {
          AFM_MODULE * mod = &mods[sel];
          const char * mitems[6];
          const char * mdescs[6];
          mitems[0] = mod->disabled ? "Enable Module" : "Disable Module";
          mdescs[0] = mod->disabled ? "Remove disable flag (active next boot)" : "Create disable flag (keeps files safe)";
          mitems[1] = mod->remove_flag ? "Cancel Removal" : "Mark for Removal on Reboot";
          mdescs[1] = mod->remove_flag ? "Remove pending uninstall flag" : "Magisk/KSU will cleanly uninstall on next boot";
          mitems[2] = "Browse Module Files";
          mdescs[2] = mod->path;
          mitems[3] = "Edit module.prop";
          mdescs[3] = "View or edit module metadata";
          mitems[4] = "Edit system.prop";
          mdescs[4] = "View, create, or edit module system.prop overrides";
          mitems[5] = "Delete Module Now";
          mdescs[5] = "Immediately delete entire module directory";

          int mpick = afm_action_sheet(hWin, mod->name, mitems, mdescs, 6);
          char fpath[AFM_PATH_MAX];
          if (mpick == 0) {
            afm_join_path(fpath, sizeof(fpath), mod->path, "disable");
            if (mod->disabled) unlink(fpath);
            else afm_touch_file(fpath);
          }
          else if (mpick == 1) {
            afm_join_path(fpath, sizeof(fpath), mod->path, "remove");
            if (mod->remove_flag) unlink(fpath);
            else afm_touch_file(fpath);
          }
          else if (mpick == 2) {
            view_mode = AFM_VIEW_FILES;
            snprintf(cur_path, sizeof(cur_path), "%s", mod->path);
          }
          else if (mpick == 3) {
            afm_join_path(fpath, sizeof(fpath), mod->path, "module.prop");
            afm_text_editor(hWin, fpath);
          }
          else if (mpick == 4) {
            afm_join_path(fpath, sizeof(fpath), mod->path, "system.prop");
            afm_text_editor(hWin, fpath);
          }
          else if (mpick == 5) {
            char q[320];
            snprintf(q, sizeof(q), "Immediately delete module:\n<b>%s</b>\n(%s)", mod->name, mod->path);
            if (aw_confirm(hWin, "Delete Module", q, "@alert", "Delete", "Cancel")) {
              if (!afm_delete_recursive(mod->path)) {
                char err[256];
                snprintf(err, sizeof(err), "Failed to delete module:\n%s", strerror(errno));
                aw_alert(hWin, "Delete Error", err, "@alert", NULL);
              }
            }
          }
        }
      }
      else if (view_mode == AFM_VIEW_SYSTEM) {
        if (sel >= 0 && sel < sys_cnt) {
          snprintf(cur_path, sizeof(cur_path), "%s", sys_paths[sel]);
          view_mode = AFM_VIEW_FILES;
        }
      }
      else if (view_mode == AFM_VIEW_TOOLS) {
        if (sel >= 0 && sel < tool_cnt) {
          switch (tool_codes[sel]) {
            case 1: {
              char dst[AFM_PATH_MAX];
              afm_join_path(dst, sizeof(dst), cur_path, afm_clip_name);
              byte ok = (afm_clip_mode == AFM_CLIP_COPY)
                        ? afm_copy_recursive(afm_clip_path, dst)
                        : afm_move_item(afm_clip_path, dst);
              if (!ok) {
                char err[256];
                snprintf(err, sizeof(err), "Paste failed:\n%s\n(%s)", dst, strerror(errno));
                aw_alert(hWin, "Paste Failed", err, "@alert", NULL);
              }
              else if (afm_clip_mode == AFM_CLIP_CUT) {
                afm_clip_mode = AFM_CLIP_NONE;
                afm_clip_path[0] = '\0';
              }
              view_mode = prev_view_mode;
            } break;
            case 2: {
              char dname[256];
              if (afm_input_dialog(hWin, "New Folder Name", "", dname, sizeof(dname))) {
                if (dname[0] != '\0' && strchr(dname, '/') == NULL) {
                  char dst[AFM_PATH_MAX];
                  afm_join_path(dst, sizeof(dst), cur_path, dname);
                  if (mkdir(dst, 0755) != 0) {
                    char err[256];
                    snprintf(err, sizeof(err), "Cannot create folder:\n%s", strerror(errno));
                    aw_alert(hWin, "Error", err, "@alert", NULL);
                  }
                }
              }
              view_mode = prev_view_mode;
            } break;
            case 3: {
              char fname[256];
              if (afm_input_dialog(hWin, "New File Name", "", fname, sizeof(fname))) {
                if (fname[0] != '\0' && strchr(fname, '/') == NULL) {
                  char dst[AFM_PATH_MAX];
                  afm_join_path(dst, sizeof(dst), cur_path, fname);
                  afm_text_editor(hWin, dst);
                }
              }
              view_mode = prev_view_mode;
            } break;
            case 4: {
              const char * nlist[128];
              const char * dlist[128];
              int mapidx[128];
              int ncnt = 0;
              for (i = 0; i < ent_cnt && ncnt < 128; i++) {
                if (entries[i].is_parent) continue;
                nlist[ncnt] = entries[i].name;
                dlist[ncnt] = entries[i].is_dir ? "Folder" : "File";
                mapidx[ncnt] = i;
                ncnt++;
              }
              int ipick = afm_action_sheet(hWin, "Select Item for Action", nlist, dlist, ncnt);
              if (ipick >= 0 && ipick < ncnt) {
                char nav[AFM_PATH_MAX] = "";
                if (afm_handle_item_actions(hWin, cur_path, &entries[mapidx[ipick]], nav, sizeof(nav)) == 2) {
                  snprintf(cur_path, sizeof(cur_path), "%s", nav);
                }
              }
              view_mode = prev_view_mode;
            } break;
            case 5:
              afm_show_hidden = afm_show_hidden ? 0 : 1;
              view_mode = prev_view_mode;
              break;
            case 6: {
              const char * target = (prev_view_mode == AFM_VIEW_MODULES) ? "/data/adb/modules" : cur_path;
              char rmsg[384];
              byte rok = afm_try_remount_rw(target, rmsg, sizeof(rmsg));
              aw_alert(hWin, rok ? "Remount RW" : "Read-Only Partition", rmsg, rok ? "@info" : "@alert", NULL);
              view_mode = prev_view_mode;
            } break;
            case 7: {
              char target[AFM_PATH_MAX];
              if (afm_input_dialog(hWin, "Go to Directory Path", cur_path, target, sizeof(target))) {
                if (afm_dir_exists(target)) {
                  view_mode = AFM_VIEW_FILES;
                  snprintf(cur_path, sizeof(cur_path), "%s", target);
                }
                else {
                  aw_alert(hWin, "Path Not Found", "Directory does not exist or is not accessible.", "@alert", NULL);
                  view_mode = prev_view_mode;
                }
              }
              else {
                view_mode = prev_view_mode;
              }
            } break;
            case 8:
              view_mode = prev_view_mode;
              break;
            case 9: {
              if (aw_confirm(hWin, "Bootloop-Saver",
                             "Disable <b>ALL</b> root modules under /data/adb/modules?\n\n"
                             "Your module files stay intact; a <b>disable</b> flag will be placed in each module so Android can boot safely.",
                             "@alert", "Disable All", "Cancel")) {
                int n = afm_set_all_modules_disabled(1);
                if (n < 0) {
                  aw_alert(hWin, "Unavailable", "/data/adb/modules is not accessible (decrypt /data first).", "@alert", NULL);
                }
                else {
                  char msg[256];
                  snprintf(msg, sizeof(msg), "Safe Mode applied!\n\n<b>%d</b> module(s) marked as disabled.", n);
                  aw_alert(hWin, "Bootloop-Saver Done", msg, "@confirm", NULL);
                }
              }
              view_mode = AFM_VIEW_MODULES;
            } break;
            case 10: {
              if (aw_confirm(hWin, "Re-Enable All Modules",
                             "Remove the <b>disable</b> flag from all modules under /data/adb/modules?",
                             "@confirm", "Enable All", "Cancel")) {
                int n = afm_set_all_modules_disabled(0);
                if (n < 0) {
                  aw_alert(hWin, "Unavailable", "/data/adb/modules is not accessible.", "@alert", NULL);
                }
                else {
                  char msg[256];
                  snprintf(msg, sizeof(msg), "<b>%d</b> module(s) re-enabled for next boot.", n);
                  aw_alert(hWin, "Modules Enabled", msg, "@confirm", NULL);
                }
              }
              view_mode = AFM_VIEW_MODULES;
            } break;
            case 11:
              afm_quick_reboot_menu(hWin);
              break;
            case 12:
              afm_backup_recovery_log(hWin);
              break;
            case 13:
              afm_export_diagnostics(hWin);
              break;
            case 14:
              afm_log_viewer_menu(hWin);
              break;
            case 15:
              afm_partition_backup_menu(hWin);
              break;
            case 16:
              afm_network_probe_tool(hWin);
              break;
          }
        }
      }
      else {
        if (sel >= 0 && sel < ent_cnt) {
          AFM_ENTRY * e = &entries[sel];
          if (e->is_dir) {
            snprintf(cur_path, sizeof(cur_path), "%s", e->fullpath);
          }
          else {
            char nav[AFM_PATH_MAX] = "";
            if (afm_handle_item_actions(hWin, cur_path, e, nav, sizeof(nav)) == 2) {
              snprintf(cur_path, sizeof(cur_path), "%s", nav);
            }
          }
        }
      }
    }
    else if (m == 5) {
      if (view_mode == AFM_VIEW_TOOLS) {
        view_mode = prev_view_mode;
      }
      else if (view_mode == AFM_VIEW_FILES && strcmp(cur_path, "/") != 0) {
        char up[AFM_PATH_MAX];
        afm_parent_path(cur_path, up, sizeof(up));
        snprintf(cur_path, sizeof(cur_path), "%s", up);
      }
      else if (view_mode == AFM_VIEW_FILES && strcmp(cur_path, "/") == 0) {
        view_mode = AFM_VIEW_SYSTEM;
      }
      else {
        running = 0;
      }
    }
    else if (m == 4) {
      running = 0;
    }
    else if (m == 7) {
      /* Live Theme / Font change triggered from 3-dot menu -> loop redraws cleanly! */
      aui_sync_theme_and_font();
    }

    aw_destroy(hWin);
    ag_ccanvas(&bg);
  }

  free(entries);
  free(mods);
  afm_active = 0;
  if (parent != NULL) {
    aw_draw(parent);
  }
  return 1;
}
