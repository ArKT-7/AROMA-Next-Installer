#ifndef __AUI_INTERNAL_H__
#define __AUI_INTERNAL_H__

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include "../edify/expr.h"
#include "../aroma.h"

#define APARSE_MAXHISTORY 256
#define MAX_FILE_GETPROP_SIZE 65536

/* Shared UI state (defined in src/ui/aui_theme.c) */
extern int     aparse_installpos;
extern int     aparse_backpos;
extern int     aparse_startpos;
extern byte    aparse_isback;
extern byte    aui_isbgredraw;
extern int     aui_minY;
extern CANVAS  aui_bg;
extern CANVAS  aui_win_bg;
extern byte    transition_style;
extern byte    aroma_has_user_transition;
extern int     aparse_history[APARSE_MAXHISTORY];
extern int     aparse_history_pos;
extern int     aparse_current_position;
extern byte    aparse_is_back_request;
extern int     aparse_last_back_view;
extern byte    af_request_font;
extern char    aroma_theme_request[64];
extern byte    aroma_theme_new_request;
extern char    aroma_user_theme[64];
extern byte    aroma_has_user_theme;
extern char    aroma_user_accent[32];
extern byte    aroma_has_user_accent;
extern byte    aroma_accent_dirty;
extern char    aroma_user_font[64];
extern char    aroma_user_font_file[96];
extern byte    aroma_has_user_font;

#define _INITBACK() \
  int func_pos = ++aparse_current_position; \
  if (aparse_history_pos<APARSE_MAXHISTORY) { \
    aparse_history[aparse_history_pos++]=func_pos; \
  } \
  if ((func_pos<aparse_installpos)||(func_pos<aparse_startpos)){ \
    aparse_backpos = func_pos; \
    return StringValue(strdup("")); \
  } \
  byte is_back_request  = (aparse_last_back_view==func_pos)?4:aparse_is_back_request+2; \
  if (aparse_last_back_view==0) { if (!aparse_is_back_request) { is_back_request = 5; }} \
  aparse_last_back_view = func_pos; \
  aparse_is_back_request = 0; \
  is_back_request = aui_map_transition(is_back_request);

#define _FINISHBACK() \
  if (func_pos==-4){ \
    return NULL; \
  } \
  aparse_backpos = func_pos;

#define _INITARGS() \
  char** args = ReadVarArgs(state, argc, argv); \
  if (args==NULL) return NULL;

#define _FREEARGS() \
  int freearg_i; \
  for (freearg_i=0;freearg_i<argc;++freearg_i) free(args[freearg_i]); \
  free(args);

/* aui_theme.c */
byte aui_map_transition(byte base_dir);
void aui_release_cached_icons(void);
void request_font_change(byte big, int size, char * fonts, byte isresload);
void apply_font_change_request(byte big);
void aui_detect_font_id(const char * spec);
byte aroma_theme_update(void);
void aui_redraw(void);
void aui_setbg(char * titlev);
void aui_ensure_ready(void);

/* aui_props.c */
char * aui_readfromfs(char * name);
void   aui_writetofs(char * name, char * value);
char * aui_readfromtmp(char * name);
void   aui_writetotmp(char * name, char * value);
char * aui_parseprop(char * filename, char * key);
char * aui_parsepropzip(char * filename, char * key);
void   aui_setvar(char * name, char * value);
void   aui_appendvar(char * name, char * value);
void   aui_delvar(char * name);
void   aui_prependvar(char * name, char * value);
void   aui_setthemecolor(char * prop, char * key, color * cl);
void   aui_setthemeconfig(char * prop, char * key, byte * b);
void   aui_langloadsave(char * dest, int max, char * key);
void   aui_strip_cr(char * s);

/* Edify Built-in Functions (aui_props.c) */
Value * AROMA_FONT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_THEME(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_EXTRACT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_FILEGETPROP(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_RECOVERYPROP(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_ZIPREAD(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_RESREAD(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_PLEASEWAIT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_WRITEFILE(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_GETFILE(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_GETVAR(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SAVEVAR(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CMP(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CAL(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_IIF(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CALIBRATE(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CALIBRATE_MATRIX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SETCOLOR(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_INI_GET(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_INI_SET(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_GETPART(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_EXEC(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_LOADLANG(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_LANG(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_INCLUDE(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_EVAL(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_IS_VOLKEY(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_ACCENT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_PRESET_SAVE(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_PRESET_LOAD(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SOUND(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_NET_STATUS(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_REQUIRE_NETWORK(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_HANDOVER_TO_RECOVERY(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_FILEMANAGER(const char * name, State * state, int argc, Expr * argv[]);

/* Edify Wizard UI Page Functions (aui_pages.c) */
Value * AROMA_ANISPLASH(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SPLASH(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_VIEWBOX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_TEXTBOX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CHECKOPT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CHECKBOX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SELECTBOX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_MENUBOX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_INSTALL(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CALIBTOOL(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_ALERT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_CONFIRM(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_TEXTDIALOG(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_EXIT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_REBOOT(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_BACK(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_GOLABEL(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_GOTO(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SLIDER(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_INPUTBOX(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_SUMMARY(const char * name, State * state, int argc, Expr * argv[]);
Value * AROMA_LIVE_APPEARANCE(const char * name, State * state, int argc, Expr * argv[]);

#endif
