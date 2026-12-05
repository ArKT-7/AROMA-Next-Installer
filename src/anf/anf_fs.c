/*
 * AROMA-Next Filemanager (ANF): Filesystem Ops, Touch Keyboard, Text Editor & Module Scanner
 */
#include "anf_internal.h"

void afm_join_path(char * out, size_t out_sz, const char * dir, const char * name) {
  if (dir == NULL || dir[0] == '\0' || strcmp(dir, "/") == 0) {
    snprintf(out, out_sz, "/%s", name);
  }
  else {
    size_t len = strlen(dir);
    if (len > 0 && dir[len - 1] == '/') {
      snprintf(out, out_sz, "%s%s", dir, name);
    }
    else {
      snprintf(out, out_sz, "%s/%s", dir, name);
    }
  }
}

void afm_parent_path(const char * path, char * out, size_t out_sz) {
  if (path == NULL || path[0] == '\0' || strcmp(path, "/") == 0) {
    snprintf(out, out_sz, "/");
    return;
  }
  snprintf(out, out_sz, "%s", path);
  size_t len = strlen(out);
  while (len > 1 && out[len - 1] == '/') {
    out[--len] = '\0';
  }
  char * slash = strrchr(out, '/');
  if (slash == NULL || slash == out) {
    snprintf(out, out_sz, "/");
  }
  else {
    *slash = '\0';
  }
}

void afm_format_size(off_t sz, char * out, size_t out_sz) {
  if (sz < 1024) {
    snprintf(out, out_sz, "%lld B", (long long) sz);
  }
  else if (sz < 1024LL * 1024LL) {
    snprintf(out, out_sz, "%.1f KB", (double) sz / 1024.0);
  }
  else if (sz < 1024LL * 1024LL * 1024LL) {
    snprintf(out, out_sz, "%.2f MB", (double) sz / (1024.0 * 1024.0));
  }
  else {
    snprintf(out, out_sz, "%.2f GB", (double) sz / (1024.0 * 1024.0 * 1024.0));
  }
}

void afm_format_mode(mode_t m, char * out, size_t out_sz) {
  char p[10];
  p[0] = (m & S_IRUSR) ? 'r' : '-';
  p[1] = (m & S_IWUSR) ? 'w' : '-';
  p[2] = (m & S_IXUSR) ? 'x' : '-';
  p[3] = (m & S_IRGRP) ? 'r' : '-';
  p[4] = (m & S_IWGRP) ? 'w' : '-';
  p[5] = (m & S_IXGRP) ? 'x' : '-';
  p[6] = (m & S_IROTH) ? 'r' : '-';
  p[7] = (m & S_IWOTH) ? 'w' : '-';
  p[8] = (m & S_IXOTH) ? 'x' : '-';
  p[9] = '\0';
  snprintf(out, out_sz, "%s (%04o)", p, (unsigned)(m & 07777));
}

byte afm_path_exists(const char * p) {
  struct stat st;
  return (p != NULL && lstat(p, &st) == 0) ? 1 : 0;
}

byte afm_dir_exists(const char * p) {
  struct stat st;
  return (p != NULL && stat(p, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
}

void afm_detect_storage_path(char * out, size_t out_sz) {
  if (afm_dir_exists("/sdcard")) {
    snprintf(out, out_sz, "/sdcard");
  }
  else if (afm_dir_exists("/data/media/0")) {
    snprintf(out, out_sz, "/data/media/0");
  }
  else {
    snprintf(out, out_sz, "/");
  }
}

/* Query /proc/mounts for longest-prefix mountpoint covering `path`.
 * Returns 1 if mounted RW, 0 if RO or unknown. */
static byte afm_mount_info(const char * path, char * out_mp, size_t mp_sz,
                           char * out_fs, size_t fs_sz) {
  if (out_mp && mp_sz > 0) snprintf(out_mp, mp_sz, "/");
  if (out_fs && fs_sz > 0) snprintf(out_fs, fs_sz, "unknown");

  FILE * fp = fopen("/proc/mounts", "r");
  if (!fp) {
    return 0;
  }

  char line[1024];
  size_t best_len = 0;
  byte best_rw = 0;
  char best_mp[256] = "/";
  char best_fs[64]  = "unknown";
  size_t path_len = strlen(path);

  while (fgets(line, sizeof(line), fp) != NULL) {
    char dev[256], mp[256], fs[64], opts[512];
    if (sscanf(line, "%255s %255s %63s %511s", dev, mp, fs, opts) != 4) {
      continue;
    }
    size_t mplen = strlen(mp);
    byte match = 0;
    if (mplen == 1 && mp[0] == '/') {
      match = 1;
    }
    else if (path_len >= mplen && strncmp(path, mp, mplen) == 0 &&
             (path[mplen] == '\0' || path[mplen] == '/')) {
      match = 1;
    }
    if (match && mplen >= best_len) {
      best_len = mplen;
      snprintf(best_mp, sizeof(best_mp), "%s", mp);
      snprintf(best_fs, sizeof(best_fs), "%s", fs);
      best_rw = 0;
      char * tok = opts;
      while (tok && *tok) {
        char * comma = strchr(tok, ',');
        size_t tlen = comma ? (size_t)(comma - tok) : strlen(tok);
        if (tlen == 2 && strncmp(tok, "rw", 2) == 0) {
          best_rw = 1;
          break;
        }
        tok = comma ? (comma + 1) : NULL;
      }
    }
  }
  fclose(fp);

  if (out_mp && mp_sz > 0) snprintf(out_mp, mp_sz, "%s", best_mp);
  if (out_fs && fs_sz > 0) snprintf(out_fs, fs_sz, "%s", best_fs);
  return best_rw;
}

byte afm_try_remount_rw(const char * path, char * msg, size_t msg_sz) {
  char mp[256], fs[64];
  byte is_rw = afm_mount_info(path, mp, sizeof(mp), fs, sizeof(fs));
  if (is_rw) {
    snprintf(msg, msg_sz, "%s (%s) is already mounted RW.", mp, fs);
    return 1;
  }
  if (strcmp(fs, "erofs") == 0) {
    snprintf(msg, msg_sz,
             "%s uses EROFS (read-only by kernel design).\n\n"
             "Use Systemless Modules (/data/adb/modules) or convert partitions beforehand with RO2RW / SystemRW.",
             mp);
    return 0;
  }

  /* Attempt direct mount syscall first */
  if (mount(NULL, mp, NULL, MS_REMOUNT, NULL) == 0) {
    if (afm_mount_info(path, mp, sizeof(mp), fs, sizeof(fs))) {
      snprintf(msg, msg_sz, "Successfully remounted %s (%s) as RW.", mp, fs);
      return 1;
    }
  }

  /* Fallback to mount helper binary */
  static const char * mount_bins[] = {
    "/sbin/mount", "/system/bin/mount", "/bin/mount", "/vendor/bin/mount", NULL
  };
  const char * mbin = NULL;
  int i;
  for (i = 0; mount_bins[i] != NULL; i++) {
    if (access(mount_bins[i], X_OK) == 0) {
      mbin = mount_bins[i];
      break;
    }
  }
  if (mbin != NULL) {
    pid_t pid = fork();
    if (pid == 0) {
      int devnull = open("/dev/null", O_WRONLY);
      if (devnull >= 0) {
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        close(devnull);
      }
      execl(mbin, "mount", "-o", "remount,rw", mp, (char *) NULL);
      _exit(127);
    }
    else if (pid > 0) {
      int st = 0;
      waitpid(pid, &st, 0);
    }
  }

  if (afm_mount_info(path, mp, sizeof(mp), fs, sizeof(fs))) {
    snprintf(msg, msg_sz, "Successfully remounted %s (%s) as RW.", mp, fs);
    return 1;
  }

  snprintf(msg, msg_sz,
           "Could not remount %s (%s) as RW.\n\n"
           "The partition may be protected by shared_blocks ext4, dm-verity, or EROFS.",
           mp, fs);
  return 0;
}

/****************************[ FILE OPERATIONS ]*******************************/

byte afm_copy_file(const char * src, const char * dst) {
  struct stat st;
  if (stat(src, &st) != 0) {
    return 0;
  }
  int in_fd = open(src, O_RDONLY);
  if (in_fd < 0) {
    return 0;
  }
  int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
  if (out_fd < 0) {
    close(in_fd);
    return 0;
  }

  char * buf = (char *) malloc(65536);
  if (!buf) {
    close(in_fd);
    close(out_fd);
    return 0;
  }

  byte ok = 1;
  ssize_t r;
  while ((r = read(in_fd, buf, 65536)) > 0) {
    ssize_t off = 0;
    while (off < r) {
      ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
      if (w <= 0) {
        ok = 0;
        break;
      }
      off += w;
    }
    if (!ok) break;
  }
  if (r < 0) ok = 0;

  free(buf);
  close(in_fd);
  close(out_fd);
  if (ok) {
    chmod(dst, st.st_mode & 07777);
  }
  return ok;
}

static byte afm_is_subpath(const char * parent, const char * child) {
  size_t plen = strlen(parent);
  if (plen == 0) return 0;
  if (strncmp(parent, child, plen) != 0) return 0;
  return (child[plen] == '\0' || child[plen] == '/') ? 1 : 0;
}

byte afm_copy_recursive(const char * src, const char * dst) {
  if (strcmp(src, dst) == 0 || afm_is_subpath(src, dst)) {
    errno = EINVAL;
    return 0;
  }
  struct stat st;
  if (lstat(src, &st) != 0) {
    return 0;
  }

  if (S_ISLNK(st.st_mode)) {
    char target[AFM_PATH_MAX];
    ssize_t n = readlink(src, target, sizeof(target) - 1);
    if (n < 0) return 0;
    target[n] = '\0';
    unlink(dst);
    return (symlink(target, dst) == 0) ? 1 : 0;
  }
  if (S_ISREG(st.st_mode)) {
    return afm_copy_file(src, dst);
  }
  if (S_ISDIR(st.st_mode)) {
    if (mkdir(dst, st.st_mode & 0777) != 0 && errno != EEXIST) {
      return 0;
    }
    DIR * d = opendir(src);
    if (!d) return 0;
    struct dirent * de;
    byte ok = 1;
    while ((de = readdir(d)) != NULL) {
      if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
        continue;
      }
      char csrc[AFM_PATH_MAX], cdst[AFM_PATH_MAX];
      afm_join_path(csrc, sizeof(csrc), src, de->d_name);
      afm_join_path(cdst, sizeof(cdst), dst, de->d_name);
      if (!afm_copy_recursive(csrc, cdst)) {
        ok = 0;
        break;
      }
    }
    closedir(d);
    chmod(dst, st.st_mode & 07777);
    return ok;
  }
  return 0;
}

byte afm_delete_recursive(const char * path) {
  if (path == NULL || path[0] == '\0' || strcmp(path, "/") == 0) {
    errno = EPERM;
    return 0;
  }
  struct stat st;
  if (lstat(path, &st) != 0) {
    return 0;
  }
  if (!S_ISDIR(st.st_mode)) {
    return (unlink(path) == 0) ? 1 : 0;
  }
  DIR * d = opendir(path);
  if (!d) return 0;
  struct dirent * de;
  byte ok = 1;
  while ((de = readdir(d)) != NULL) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
      continue;
    }
    char child[AFM_PATH_MAX];
    afm_join_path(child, sizeof(child), path, de->d_name);
    if (!afm_delete_recursive(child)) {
      ok = 0;
      break;
    }
  }
  closedir(d);
  if (!ok) return 0;
  return (rmdir(path) == 0) ? 1 : 0;
}

byte afm_move_item(const char * src, const char * dst) {
  if (strcmp(src, dst) == 0 || afm_is_subpath(src, dst)) {
    errno = EINVAL;
    return 0;
  }
  if (rename(src, dst) == 0) {
    return 1;
  }
  if (errno == EXDEV) {
    if (!afm_copy_recursive(src, dst)) {
      return 0;
    }
    return afm_delete_recursive(src);
  }
  return 0;
}

/*************************[ DIALOG / UI HELPERS ]******************************/

static void afm_draw_modal_chrome(CANVAS * bg, int winX, int winY, int winW, int winH,
                                  int titH, const char * title) {
  if (!atheme_draw("img.dialog", bg, winX, winY, winW, winH)) {
    ag_roundgrad(bg, winX - 1, winY - 1, winW + 2, winH + 2,
                 acfg()->border, acfg()->border_g, (acfg()->roundsz * agdp()) + 1);
    ag_roundgrad(bg, winX, winY, winW, winH,
                 acfg()->dialogbg, acfg()->dialogbg_g, acfg()->roundsz * agdp());
  }
  if (!atheme_draw("img.dialog.titlebar", bg, winX, winY, winW, titH)) {
    ag_roundgrad_ex(bg, winX, winY, winW, titH,
                    acfg()->dlgtitlebg, acfg()->dlgtitlebg_g,
                    acfg()->roundsz * agdp(), 1, 1, 0, 0);
  }
  int dlg_id = atheme_id("img.dialog");
  if (!(dlg_id >= 0 && acfg()->theme_9p[dlg_id]) && acfg()->border != acfg()->dialogbg) {
    int bw = agdp() / 3;
    if (bw < 2) bw = 2;
    int bh = (bw > 2) ? 2 : bw;
    ag_rect(bg, winX, winY, winW, bw, acfg()->border);
    ag_rect(bg, winX, winY + winH - bw, winW, bw, acfg()->border);
    ag_rect(bg, winX, winY, bw, winH, acfg()->border);
    ag_rect(bg, winX + winW - bw, winY, bw, winH, acfg()->border);
    if (titH > bw) {
      ag_rect(bg, winX, winY + titH - bh, winW, bh, acfg()->border);
    }
  }
  int titW = ag_txtwidth((char *) title, 1);
  int titX = winX + (winW - titW) / 2;
  int titY = winY + (titH - ag_fontheight(1)) / 2;
  ag_textf(bg, titW, titX + 1, titY + 1, (char *) title, acfg()->dlgtitlebg_g, 1);
  ag_text(bg, titW, titX, titY, (char *) title, acfg()->dlgtitlefg, 1);
}

/* Modal picker menu returning 0-based selected index, or -1 if cancelled. */
static int afm_action_sheet(AWINDOWP parent, const char * title,
                            const char ** items, const char ** descs, int count) {
  if (count <= 0) return -1;

  int pad  = agdp() * 4;
  int winW = agw() - (pad * 2);
  int btnH = agdp() * 20;
  int titH = ag_fontheight(1) + (pad * 2);
  int maxListH = (agh() * 58) / 100;
  int estItemH = ag_fontheight(0) * 3 + (agdp() * 6);
  int listH = estItemH * count;
  if (listH > maxListH) listH = maxListH;
  if (listH < (agh() * 25) / 100) listH = (agh() * 25) / 100;

  int winH  = titH + listH + btnH + (pad * 3);
  int winX  = pad;
  int winY  = (agh() - winH) / 2;
  int listX = winX + pad;
  int listW = winW - (pad * 2);
  int listY = winY + titH + pad;
  int btnY  = listY + listH + pad;

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  ag_rectopa(&bg, 0, 0, agw(), agh(), AG_COLOR_BLACK, 175);
  afm_draw_modal_chrome(&bg, winX, winY, winW, winH, titH, title);

  AWINDOWP hWin = aw(&bg);
  ACONTROLP menu = acmenu(hWin, listX, listY, listW, listH, 6);
  int i;
  for (i = 0; i < count; i++) {
    acmenu_add(menu, (char *) items[i], (char *)(descs && descs[i] ? descs[i] : ""), "");
  }
  acbutton(hWin, listX, btnY, listW, btnH, acfg()->text_back, 0, 5);

  aw_set_on_dialog(1);
  aw_show_ex(hWin, 4, 0, NULL);

  int picked = -1;
  byte loop = 1;
  while (loop) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6:
        picked = acmenu_getselectedindex(menu);
        loop = 0;
        break;
      case 5:
        picked = -1;
        loop = 0;
        break;
    }
  }

  aw_destroy(hWin);
  ag_ccanvas(&bg);
  aw_set_on_dialog(0);
  if (parent != NULL) {
    aw_draw(parent);
  }
  return picked;
}

/***********************[ ON-SCREEN TOUCH KEYBOARD ]***************************/

static void afm_utf8_pop_char(char * buf) {
  size_t len = strlen(buf);
  if (len == 0) return;
  size_t pos = len - 1;
  while (pos > 0 && (((unsigned char) buf[pos]) & 0xC0u) == 0x80u) {
    pos--;
  }
  buf[pos] = '\0';
}

/* Full touch QWERTY + symbol keyboard dialog (shared by ANF and Edify inputbox()).
 * Optional desc renders a wrapped subtitle above the input field; max_len caps characters (<= 511).
 * Returns 1 if user pressed OK (out_buf updated), 0 if Cancelled / Back. */
byte afm_input_dialog_ex(AWINDOWP parent, const char * title, const char * desc,
                         const char * initial, char * out_buf, size_t out_sz, int max_len) {
  static const char * rows_lower[3][10] = {
    { "q","w","e","r","t","y","u","i","o","p" },
    { "a","s","d","f","g","h","j","k","l","-" },
    { "z","x","c","v","b","n","m",".","_","/" }
  };
  static const char * rows_upper[3][10] = {
    { "Q","W","E","R","T","Y","U","I","O","P" },
    { "A","S","D","F","G","H","J","K","L","=" },
    { "Z","X","C","V","B","N","M",",",":","/" }
  };
  static const char * rows_sym[3][10] = {
    { "1","2","3","4","5","6","7","8","9","0" },
    { "!","@","#","$","%","&","*","(",")","-" },
    { "+","=","[","]","\"","'","~",";","?","\\" }
  };

  if (max_len <= 0 || max_len > 511) {
    max_len = 511;
  }

  char text[512];
  snprintf(text, sizeof(text), "%s", (initial != NULL) ? initial : "");
  if ((int) strlen(text) > max_len) {
    text[max_len] = '\0';
  }

  byte mode = 0; /* 0 = lower, 1 = upper, 2 = symbols */
  byte result = 0;
  byte running = 1;

  int pad   = agdp() * 3;
  int winW  = aw_modal_width(pad, 250);
  int inW   = winW - (pad * 2);
  int titH  = ag_fontheight(1) + (pad * 2);
  int descH = 0;
  if (desc != NULL && desc[0] != '\0') {
    descH = ag_txtheight(inW, (char *) desc, 0) + pad;
    int maxDescH = ag_fontheight(0) * 4 + pad;
    if (descH > maxDescH) descH = maxDescH;
  }
  int boxH  = ag_fontheight(0) * 2 + (pad * 2);
  int keyH  = agdp() * 18;
  int kpad  = agdp();
  if (kpad < 2) kpad = 2;
  int btnH  = agdp() * 19;
  int winH  = titH + descH + boxH + (keyH * 4) + btnH + (kpad * 5) + (pad * 4);
  if (winH > agh() - (pad * 2)) {
    keyH = agdp() * 14;
    btnH = agdp() * 16;
    winH = titH + descH + boxH + (keyH * 4) + btnH + (kpad * 5) + (pad * 4);
  }
  int winX  = (agw() - winW) / 2;
  int winY  = (agh() - winH) / 2;
  if (winY < pad) winY = pad;
  int inX   = winX + pad;
  int descY = winY + titH + pad;
  int boxY  = descY + descH;
  int kbY   = boxY + boxH + pad;
  int keyW  = (inW - (kpad * 9)) / 10;

  while (running) {
    CANVAS bg;
    ag_canvas(&bg, agw(), agh());
    ag_draw(&bg, agc(), 0, 0);
    ag_rectopa(&bg, 0, 0, agw(), agh(), AG_COLOR_BLACK, 185);
    afm_draw_modal_chrome(&bg, winX, winY, winW, winH, titH, title);

    if (descH > 0 && desc != NULL && desc[0] != '\0') {
      ag_text(&bg, inW, inX, descY, (char *) desc, acfg()->dialogfg, 0);
    }

    /* Input preview box */
    ag_roundgrad(&bg, inX - 1, boxY - 1, inW + 2, boxH + 2,
                 acfg()->border, acfg()->border_g, agdp() * 2);
    ag_roundgrad(&bg, inX, boxY, inW, boxH,
                 acfg()->textbg, acfg()->textbg, agdp() * 2);

    char disp[520];
    snprintf(disp, sizeof(disp), "%s_", text);
    /* Trim left side for preview if text exceeds input box width */
    const char * show = disp;
    int maxTxtW = inW - (pad * 2);
    while (*show && ag_txtwidth((char *) show, 0) > maxTxtW) {
      show++;
    }
    ag_text(&bg, maxTxtW, inX + pad, boxY + (boxH - ag_fontheight(0)) / 2,
            (char *) show, acfg()->textfg, 0);

    AWINDOWP hWin = aw(&bg);

    /* 3 x 10 character rows -> touchmsg 100..129 */
    int r, c;
    for (r = 0; r < 3; r++) {
      int ry = kbY + r * (keyH + kpad);
      for (c = 0; c < 10; c++) {
        const char * lbl = (mode == 0) ? rows_lower[r][c] :
                           (mode == 1) ? rows_upper[r][c] : rows_sym[r][c];
        int kx = inX + c * (keyW + kpad);
        acbutton(hWin, kx, ry, keyW, keyH, (char *) lbl, 0, (byte)(100 + r * 10 + c));
      }
    }

    /* Row 4: Shift/ABC | 123/abc | Space | Clear | Del */
    int r4y = kbY + 3 * (keyH + kpad);
    int wShift = (inW * 18) / 100;
    int wSym   = (inW * 18) / 100;
    int wClr   = (inW * 16) / 100;
    int wDel   = (inW * 18) / 100;
    int wSpc   = inW - (wShift + wSym + wClr + wDel + kpad * 4);
    int curx   = inX;

    acbutton(hWin, curx, r4y, wShift, keyH, (mode == 1) ? "abc" : "ABC", 0, 60);
    curx += wShift + kpad;
    acbutton(hWin, curx, r4y, wSym, keyH, (mode == 2) ? "abc" : "123", 0, 61);
    curx += wSym + kpad;
    acbutton(hWin, curx, r4y, wSpc, keyH, "Space", 0, 62);
    curx += wSpc + kpad;
    acbutton(hWin, curx, r4y, wClr, keyH, "Clr", 0, 63);
    curx += wClr + kpad;
    acbutton(hWin, curx, r4y, wDel, keyH, "Del", 0, 64);

    /* Bottom row: Cancel (left) | OK (right) */
    int actY = r4y + keyH + pad;
    int actW = (inW - pad) / 2;
    acbutton(hWin, inX, actY, actW, btnH, acfg()->text_back, 0, 5);
    acbutton(hWin, inX + actW + pad, actY, actW, btnH, acfg()->text_ok, 0, 6);

    aw_set_on_dialog(1);
    aw_show_ex(hWin, 4, 0, NULL);

    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);
    if (m >= 100 && m < 130) {
      int idx = m - 100;
      const char * ch = (mode == 0) ? rows_lower[idx / 10][idx % 10] :
                        (mode == 1) ? rows_upper[idx / 10][idx % 10] :
                                      rows_sym[idx / 10][idx % 10];
      size_t curlen = strlen(text);
      size_t addlen = strlen(ch);
      if (curlen + addlen <= (size_t) max_len && curlen + addlen + 1 < sizeof(text)) {
        strcat(text, ch);
        ani_audio_play("key");
      }
    }
    else if (m == 60) {
      mode = (mode == 1) ? 0 : 1;
    }
    else if (m == 61) {
      mode = (mode == 2) ? 0 : 2;
    }
    else if (m == 62) {
      size_t curlen = strlen(text);
      if (curlen + 1 <= (size_t) max_len && curlen + 2 < sizeof(text)) {
        text[curlen] = ' ';
        text[curlen + 1] = '\0';
        ani_audio_play("key");
      }
    }
    else if (m == 63) {
      text[0] = '\0';
      ani_audio_play("back");
    }
    else if (m == 64) {
      afm_utf8_pop_char(text);
      ani_audio_play("back");
    }
    else if (m == 6) {
      snprintf(out_buf, out_sz, "%s", text);
      ani_audio_play("ok");
      result = 1;
      running = 0;
    }
    else if (m == 5) {
      result = 0;
      running = 0;
    }

    aw_destroy(hWin);
    ag_ccanvas(&bg);
    aw_set_on_dialog(0);
  }

  if (parent != NULL) {
    aw_draw(parent);
  }
  return result;
}

static byte afm_input_dialog(AWINDOWP parent, const char * title,
                             const char * initial, char * out_buf, size_t out_sz) {
  return afm_input_dialog_ex(parent, title, NULL, initial, out_buf, out_sz, 511);
}

/************************[ TEXT VIEWER & LINE EDITOR ]*************************/

static byte afm_save_lines(const char * path, char ** lines, int line_cnt, mode_t orig_mode) {
  FILE * fp = fopen(path, "wb");
  if (!fp) {
    return 0;
  }
  int i;
  for (i = 0; i < line_cnt; i++) {
    fputs(lines[i], fp);
    fputc('\n', fp);
  }
  int ok = (ferror(fp) == 0) ? 1 : 0;
  if (fclose(fp) != 0) ok = 0;
  if (ok && orig_mode != 0) {
    chmod(path, orig_mode & 07777);
  }
  return (byte) ok;
}

void afm_text_editor(AWINDOWP parent, const char * filepath) {
  struct stat st;
  mode_t orig_mode = 0644;
  byte exists = (stat(filepath, &st) == 0) ? 1 : 0;
  if (exists) {
    orig_mode = st.st_mode;
    if (st.st_size > AFM_MAX_EDIT_SZ) {
      aw_alert(parent, "File Too Large",
               "Text editor supports files up to 256 KB.\nThis file exceeds the limit.",
               "@alert", NULL);
      return;
    }
  }

  char ** lines = (char **) calloc(AFM_MAX_LINES, sizeof(char *));
  if (!lines) return;
  int line_cnt = 0;

  if (exists) {
    FILE * fp = fopen(filepath, "rb");
    if (!fp) {
      free(lines);
      char err[256];
      snprintf(err, sizeof(err), "Cannot open file:\n%s\n(%s)", filepath, strerror(errno));
      aw_alert(parent, "Read Error", err, "@alert", NULL);
      return;
    }
    size_t fsz = (size_t) st.st_size;
    char * raw = (char *) malloc(fsz + 1);
    if (!raw) {
      fclose(fp);
      free(lines);
      return;
    }
    size_t nread = fread(raw, 1, fsz, fp);
    fclose(fp);
    raw[nread] = '\0';

    /* Reject binary files (NUL byte in first 512 bytes) */
    size_t chk = (nread < 512) ? nread : 512;
    size_t k;
    for (k = 0; k < chk; k++) {
      if (raw[k] == '\0') {
        free(raw);
        free(lines);
        aw_alert(parent, "Binary File",
                 "This appears to be a binary file and cannot be edited as plain text.",
                 "@alert", NULL);
        return;
      }
    }

    char * p = raw;
    while (*p && line_cnt < AFM_MAX_LINES) {
      char * nl = strchr(p, '\n');
      size_t llen = nl ? (size_t)(nl - p) : strlen(p);
      while (llen > 0 && p[llen - 1] == '\r') {
        llen--;
      }
      lines[line_cnt] = (char *) malloc(llen + 1);
      if (lines[line_cnt]) {
        memcpy(lines[line_cnt], p, llen);
        lines[line_cnt][llen] = '\0';
        line_cnt++;
      }
      if (!nl) break;
      p = nl + 1;
    }
    free(raw);
  }

  if (line_cnt == 0) {
    lines[0] = strdup("");
    line_cnt = 1;
  }

  byte dirty = 0;
  byte running = 1;
  const char * base = strrchr(filepath, '/');
  base = base ? (base + 1) : filepath;

  while (running) {
    int pad  = agdp() * 2;
    int capH = ag_fontheight(1) + (pad * 2);
    int navH = agdp() * 24;
    int subH = ag_fontheight(0) + (pad * 2);
    int listY = capH + subH;
    int listH = agh() - listY - navH;

    CANVAS bg;
    ag_canvas(&bg, agw(), agh());
    ag_rect(&bg, 0, 0, agw(), agh(), acfg()->winbg);
    if (!atheme_id_draw(0, &bg, 0, 0, agw(), agh())) {
      ag_roundgrad(&bg, 0, 0, agw(), agh(), acfg()->winbg, acfg()->winbg_g, 0);
    }
    if (!atheme_id_draw(1, &bg, 0, 0, agw(), capH)) {
      ag_roundgrad_ex(&bg, 0, 0, agw(), capH, acfg()->titlebg, acfg()->titlebg_g, 0, 1, 1, 0, 0);
    }
    if (!atheme_id_draw(2, &bg, 0, agh() - navH, agw(), navH)) {
      ag_roundgrad_ex(&bg, 0, agh() - navH, agw(), navH, acfg()->navbg, acfg()->navbg_g, 0, 0, 0, 1, 1);
    }

    char hdr[160];
    snprintf(hdr, sizeof(hdr), "%s%s", base, dirty ? " *" : "");
    int hdrW = ag_txtwidth(hdr, 1);
    ag_text(&bg, hdrW, (agw() - hdrW) / 2, pad, hdr, acfg()->titlefg, 1);

    char sub[256];
    snprintf(sub, sizeof(sub), "%d lines • Tap any line to edit/insert/delete", line_cnt);
    ag_rect(&bg, 0, capH, agw(), subH, acfg()->controlbg);
    ag_text(&bg, agw() - pad * 2, pad, capH + pad, sub, acfg()->controlfg, 0);

    AWINDOWP hWin = aw(&bg);
    ACONTROLP menu = acmenu(hWin, 0, listY, agw(), listH, 10);
    int i;
    for (i = 0; i < line_cnt; i++) {
      char lnum[32];
      snprintf(lnum, sizeof(lnum), "Line %03d", i + 1);
      acmenu_add(menu, lines[i][0] ? lines[i] : "(empty line)", lnum, "");
    }

    int btnY = agh() - navH + pad;
    int btnH = navH - (pad * 2);
    int btnW = (agw() - (pad * 4)) / 3;
    acbutton(hWin, pad, btnY, btnW, btnH, acfg()->text_back, 0, 5);
    acbutton(hWin, pad * 2 + btnW, btnY, btnW, btnH, "+ Add Line", 0, 11);
    acbutton(hWin, pad * 3 + btnW * 2, btnY, btnW, btnH, dirty ? "Save *" : "Save", 0, 12);

    aw_show_ex(hWin, 4, 0, NULL);
    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);

    if (m == 10) {
      int sel = acmenu_getselectedindex(menu);
      if (sel >= 0 && sel < line_cnt) {
        const char * acts[] = { "Edit Line", "Insert Line Below", "Delete Line" };
        const char * desc[] = { "Modify this line with keyboard", "Insert a new line below", "Remove this line" };
        char ltitle[48];
        snprintf(ltitle, sizeof(ltitle), "Line %d", sel + 1);
        int pick = afm_action_sheet(hWin, ltitle, acts, desc, 3);
        if (pick == 0) {
          char edited[512];
          if (afm_input_dialog(hWin, ltitle, lines[sel], edited, sizeof(edited))) {
            free(lines[sel]);
            lines[sel] = strdup(edited);
            dirty = 1;
          }
        }
        else if (pick == 1 && line_cnt < AFM_MAX_LINES) {
          char added[512];
          if (afm_input_dialog(hWin, "Insert Line", "", added, sizeof(added))) {
            int j;
            for (j = line_cnt; j > sel + 1; j--) {
              lines[j] = lines[j - 1];
            }
            lines[sel + 1] = strdup(added);
            line_cnt++;
            dirty = 1;
          }
        }
        else if (pick == 2) {
          free(lines[sel]);
          int j;
          for (j = sel; j < line_cnt - 1; j++) {
            lines[j] = lines[j + 1];
          }
          line_cnt--;
          if (line_cnt == 0) {
            lines[0] = strdup("");
            line_cnt = 1;
          }
          dirty = 1;
        }
      }
    }
    else if (m == 11 && line_cnt < AFM_MAX_LINES) {
      char added[512];
      if (afm_input_dialog(hWin, "Add New Line", "", added, sizeof(added))) {
        lines[line_cnt++] = strdup(added);
        dirty = 1;
      }
    }
    else if (m == 12) {
      if (afm_save_lines(filepath, lines, line_cnt, orig_mode)) {
        dirty = 0;
        aw_alert(hWin, "Saved", "File saved successfully.", "@info", NULL);
      }
      else {
        char err[256];
        snprintf(err, sizeof(err),
                 "Failed to save file:\n%s\n\nError: %s\n(Check if partition is RW)",
                 filepath, strerror(errno));
        aw_alert(hWin, "Save Failed", err, "@alert", NULL);
      }
    }
    else if (m == 5 || m == 4) {
      if (dirty) {
        if (aw_confirm(hWin, "Unsaved Changes",
                       "Save changes before closing?", "@alert", "Save", "Discard")) {
          afm_save_lines(filepath, lines, line_cnt, orig_mode);
        }
      }
      running = 0;
    }

    aw_destroy(hWin);
    ag_ccanvas(&bg);
  }

  int i;
  for (i = 0; i < line_cnt; i++) {
    free(lines[i]);
  }
  free(lines);
  if (parent != NULL) {
    aw_draw(parent);
  }
}

/**************************[ MODULE MANAGER CORE ]*****************************/

static void afm_parse_module_prop(AFM_MODULE * mod) {
  char ppath[AFM_PATH_MAX];
  afm_join_path(ppath, sizeof(ppath), mod->path, "module.prop");
  snprintf(mod->name, sizeof(mod->name), "%s", mod->id);
  mod->version[0] = '\0';
  mod->author[0]  = '\0';
  mod->desc[0]    = '\0';

  FILE * fp = fopen(ppath, "r");
  if (!fp) return;
  char line[512];
  while (fgets(line, sizeof(line), fp) != NULL) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
      line[--len] = '\0';
    }
    if (strncmp(line, "name=", 5) == 0 && line[5]) {
      snprintf(mod->name, sizeof(mod->name), "%s", line + 5);
    }
    else if (strncmp(line, "version=", 8) == 0) {
      snprintf(mod->version, sizeof(mod->version), "%s", line + 8);
    }
    else if (strncmp(line, "author=", 7) == 0) {
      snprintf(mod->author, sizeof(mod->author), "%s", line + 7);
    }
    else if (strncmp(line, "description=", 12) == 0) {
      snprintf(mod->desc, sizeof(mod->desc), "%s", line + 12);
    }
  }
  fclose(fp);
}

static int afm_cmp_modules(const void * a, const void * b) {
  const AFM_MODULE * ma = (const AFM_MODULE *) a;
  const AFM_MODULE * mb = (const AFM_MODULE *) b;
  return strcasecmp(ma->name, mb->name);
}

int afm_scan_modules(AFM_MODULE * mods, int max_mods) {
  const char * root = "/data/adb/modules";
  DIR * d = opendir(root);
  if (!d) return 0;

  int cnt = 0;
  struct dirent * de;
  while ((de = readdir(d)) != NULL && cnt < max_mods) {
    if (de->d_name[0] == '.') continue;
    char mpath[AFM_PATH_MAX];
    afm_join_path(mpath, sizeof(mpath), root, de->d_name);
    if (!afm_dir_exists(mpath)) continue;

    AFM_MODULE * m = &mods[cnt];
    memset(m, 0, sizeof(*m));
    snprintf(m->id, sizeof(m->id), "%s", de->d_name);
    snprintf(m->path, sizeof(m->path), "%s", mpath);
    afm_parse_module_prop(m);

    char flagp[AFM_PATH_MAX];
    afm_join_path(flagp, sizeof(flagp), mpath, "disable");
    m->disabled = afm_path_exists(flagp);
    afm_join_path(flagp, sizeof(flagp), mpath, "remove");
    m->remove_flag = afm_path_exists(flagp);
    afm_join_path(flagp, sizeof(flagp), mpath, "update");
    m->update_flag = afm_path_exists(flagp);
    cnt++;
  }
  closedir(d);

  if (cnt > 1) {
    qsort(mods, (size_t) cnt, sizeof(AFM_MODULE), afm_cmp_modules);
  }
  return cnt;
}

void afm_touch_file(const char * p) {
  int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd >= 0) close(fd);
}

/**************************[ FILE BROWSER CORE ]*******************************/

static int afm_cmp_entries(const void * a, const void * b) {
  const AFM_ENTRY * ea = (const AFM_ENTRY *) a;
  const AFM_ENTRY * eb = (const AFM_ENTRY *) b;
  if (ea->is_parent != eb->is_parent) return ea->is_parent ? -1 : 1;
  if (ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
  return strcasecmp(ea->name, eb->name);
}

int afm_scan_dir(const char * dirpath, AFM_ENTRY * entries, int max_entries) {
  int cnt = 0;
  if (strcmp(dirpath, "/") != 0 && cnt < max_entries) {
    AFM_ENTRY * pe = &entries[cnt++];
    memset(pe, 0, sizeof(*pe));
    snprintf(pe->name, sizeof(pe->name), "..");
    afm_parent_path(dirpath, pe->fullpath, sizeof(pe->fullpath));
    pe->is_dir    = 1;
    pe->is_parent = 1;
  }

  DIR * d = opendir(dirpath);
  if (!d) return cnt;

  struct dirent * de;
  while ((de = readdir(d)) != NULL && cnt < max_entries) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
      continue;
    }
    if (!afm_show_hidden && de->d_name[0] == '.') {
      continue;
    }
    AFM_ENTRY * e = &entries[cnt];
    memset(e, 0, sizeof(*e));
    snprintf(e->name, sizeof(e->name), "%s", de->d_name);
    afm_join_path(e->fullpath, sizeof(e->fullpath), dirpath, de->d_name);

    struct stat lst, st;
    if (lstat(e->fullpath, &lst) == 0) {
      e->mode    = lst.st_mode;
      e->size    = lst.st_size;
      e->is_link = S_ISLNK(lst.st_mode) ? 1 : 0;
      if (e->is_link && stat(e->fullpath, &st) == 0) {
        e->is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
      }
      else {
        e->is_dir = S_ISDIR(lst.st_mode) ? 1 : 0;
      }
    }
    cnt++;
  }
  closedir(d);

  if (cnt > 1) {
    qsort(entries, (size_t) cnt, sizeof(AFM_ENTRY), afm_cmp_entries);
  }
  return cnt;
}

void afm_chmod_dialog(AWINDOWP parent, const AFM_ENTRY * e) {
  const char * items[] = {
    "0644 (rw-r--r--) — Standard File",
    "0755 (rwxr-xr-x) — Executable / Folder",
    "0777 (rwxrwxrwx) — Full Access",
    "0600 (rw-------) — Private File",
    "Custom Octal Mode..."
  };
  const char * descs[] = {
    "Owner read/write, others read",
    "Owner full, others read/execute",
    "Read/write/execute for all",
    "Owner read/write only",
    "Enter custom octal (e.g. 0664)"
  };
  int pick = afm_action_sheet(parent, "Set Permissions (chmod)", items, descs, 5);
  mode_t mode = 0;
  if (pick == 0) mode = 0644;
  else if (pick == 1) mode = 0755;
  else if (pick == 2) mode = 0777;
  else if (pick == 3) mode = 0600;
  else if (pick == 4) {
    char oct[32];
    char cur[16];
    snprintf(cur, sizeof(cur), "%04o", (unsigned)(e->mode & 07777));
    if (!afm_input_dialog(parent, "Octal Mode (e.g. 0644)", cur, oct, sizeof(oct))) {
      return;
    }
    char * endp = NULL;
    unsigned long v = strtoul(oct, &endp, 8);
    if (endp == oct || *endp != '\0' || v > 07777) {
      aw_alert(parent, "Invalid Mode", "Please enter a valid octal permission (0000 - 0777).", "@alert", NULL);
      return;
    }
    mode = (mode_t) v;
  }
  else {
    return;
  }

  if (chmod(e->fullpath, mode) == 0) {
    char okmsg[192];
    snprintf(okmsg, sizeof(okmsg), "Permissions for %s updated to %04o.", e->name, (unsigned) mode);
    aw_alert(parent, "Permissions Updated", okmsg, "@info", NULL);
  }
  else {
    char err[256];
    snprintf(err, sizeof(err), "chmod failed for %s:\n%s", e->name, strerror(errno));
    aw_alert(parent, "chmod Failed", err, "@alert", NULL);
  }
}

void afm_show_properties(AWINDOWP parent, const AFM_ENTRY * e) {
  struct stat lst;
  if (lstat(e->fullpath, &lst) != 0) {
    aw_alert(parent, "Properties", "Cannot stat item.", "@alert", NULL);
    return;
  }
  char szbuf[64], modebuf[64], mp[256], fs[64];
  afm_format_size(lst.st_size, szbuf, sizeof(szbuf));
  afm_format_mode(lst.st_mode, modebuf, sizeof(modebuf));
  byte rw = afm_mount_info(e->fullpath, mp, sizeof(mp), fs, sizeof(fs));

  char linkinfo[320] = "";
  if (S_ISLNK(lst.st_mode)) {
    char tgt[256];
    ssize_t n = readlink(e->fullpath, tgt, sizeof(tgt) - 1);
    if (n >= 0) {
      tgt[n] = '\0';
      snprintf(linkinfo, sizeof(linkinfo), "\n<b>Target:</b> %s", tgt);
    }
  }

  char info[1024];
  snprintf(info, sizeof(info),
           "<b>Path:</b> %s\n"
           "<b>Type:</b> %s%s\n"
           "<b>Size:</b> %s (%lld bytes)\n"
           "<b>Mode:</b> %s\n"
           "<b>Owner:</b> UID %u : GID %u\n"
           "<b>Mount:</b> %s (%s, %s)",
           e->fullpath,
           e->is_link ? "Symlink" : (e->is_dir ? "Directory" : "File"),
           linkinfo,
           szbuf, (long long) lst.st_size,
           modebuf,
           (unsigned) lst.st_uid, (unsigned) lst.st_gid,
           mp, fs, rw ? "RW" : "RO");
  aw_alert(parent, "Item Properties", info, "@info", NULL);
}

