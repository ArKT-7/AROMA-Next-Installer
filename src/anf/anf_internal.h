#ifndef __ANF_INTERNAL_H__
#define __ANF_INTERNAL_H__

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../../libs/minzip/Zip.h"
#include "../aroma.h"

#define AFM_PATH_MAX      1024
#define AFM_MAX_ENTRIES   1024
#define AFM_MAX_EDIT_SZ   (256 * 1024)
#define AFM_MAX_LINES     4096

#define AFM_VIEW_MODULES  0
#define AFM_VIEW_FILES    1
#define AFM_VIEW_SYSTEM   2
#define AFM_VIEW_TOOLS    3

#define AFM_CLIP_NONE     0
#define AFM_CLIP_COPY     1
#define AFM_CLIP_CUT      2

typedef struct {
  char   name[256];
  char   fullpath[AFM_PATH_MAX];
  mode_t mode;
  off_t  size;
  byte   is_dir;
  byte   is_link;
  byte   is_parent;
} AFM_ENTRY;

typedef struct {
  char id[256];
  char path[AFM_PATH_MAX];
  char name[128];
  char version[64];
  char author[64];
  char desc[256];
  byte disabled;
  byte remove_flag;
  byte update_flag;
} AFM_MODULE;

extern byte afm_active;
extern byte afm_show_hidden;
extern byte afm_clip_mode;
extern char afm_clip_path[AFM_PATH_MAX];
extern char afm_clip_name[256];

/* anf_fs.c */
void afm_join_path(char * out, size_t out_sz, const char * dir, const char * name);
void afm_parent_path(const char * path, char * out, size_t out_sz);
void afm_format_size(off_t sz, char * out, size_t out_sz);
void afm_format_mode(mode_t m, char * out, size_t out_sz);
byte afm_path_exists(const char * p);
byte afm_dir_exists(const char * p);
void afm_detect_storage_path(char * out, size_t out_sz);
byte afm_try_remount_rw(const char * path, char * msg, size_t msg_sz);
byte afm_mount_info(const char * path, char * out_mp, size_t mp_sz, char * out_fs, size_t fs_sz);
int  afm_action_sheet(AWINDOWP parent, const char * title, const char ** items, const char ** descs, int count);
byte afm_input_dialog(AWINDOWP parent, const char * title, const char * initial, char * out_buf, size_t out_sz);
byte afm_copy_file(const char * src, const char * dst);
byte afm_copy_recursive(const char * src, const char * dst);
byte afm_delete_recursive(const char * path);
byte afm_move_item(const char * src, const char * dst);
void afm_text_editor(AWINDOWP parent, const char * filepath);
int  afm_scan_modules(AFM_MODULE * mods, int max_mods);
void afm_touch_file(const char * p);
int  afm_scan_dir(const char * dirpath, AFM_ENTRY * entries, int max_entries);
void afm_chmod_dialog(AWINDOWP parent, const AFM_ENTRY * e);
void afm_show_properties(AWINDOWP parent, const AFM_ENTRY * e);

/* anf_rescue.c */
byte afm_is_zip_file(const char * name);
void afm_inspect_zip(AWINDOWP parent, const char * zip_path);
void afm_extract_zip(AWINDOWP parent, const char * zip_path, const char * cur_dir, const char * zip_name);
int  afm_set_all_modules_disabled(byte disable_all);
void afm_quick_reboot_menu(AWINDOWP parent);
void afm_backup_recovery_log(AWINDOWP parent);
void afm_export_diagnostics(AWINDOWP parent);
void afm_log_viewer_menu(AWINDOWP parent);
void afm_partition_backup_menu(AWINDOWP parent);
void afm_network_probe_tool(AWINDOWP parent);
byte afm_handle_item_actions(AWINDOWP parent, const char * cur_dir, const AFM_ENTRY * e, char * nav_target, size_t nav_sz);

#endif
