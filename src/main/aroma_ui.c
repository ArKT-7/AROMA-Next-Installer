/*
 * AROMA-Next UI: Edify Function Registration & Session Orchestrator
 */
#include "../ui/aui_internal.h"
#include "../ui/aui_wizard.h"

void RegisterAroma() {
  //-- CONFIG FUNCTIONS
  RegisterFunction("setcolor",      AROMA_SETCOLOR);      //-- SET AROMA COLORSET
  RegisterFunction("ini_set",       AROMA_INI_SET);       //-- SET INI CONFIGURATION
  RegisterFunction("ini_get",       AROMA_INI_GET);       //-- GET INI CONFIGURATION
  RegisterFunction("calibrate",     AROMA_CALIBRATE);     //-- SET CALIBRATION DATA
  RegisterFunction("calibrate_matrix",     AROMA_CALIBRATE_MATRIX); //-- SET CALIBRATION MATRIX
  RegisterFunction("calibtool",     AROMA_CALIBTOOL);     //-- SHOW CALIBRATING TOOL
  //-- SET THEME
  RegisterFunction("theme",         AROMA_THEME);         //-- SET THEME
  RegisterFunction("accent",        AROMA_ACCENT);        //-- SET LIVE ACCENT COLOR
  RegisterFunction("is_volkey",     AROMA_IS_VOLKEY);     //-- CHECK BOOTMODE=1 VOLKEY MODE
  RegisterFunction("fontload",      AROMA_FONT);          //-- LOAD FONTS
  RegisterFunction("fontresload",   AROMA_FONT);          //-- LOAD FONTS
  //-- LANGUAGE FUNCTIONS
  RegisterFunction("loadlang",      AROMA_LOADLANG);       //-- Load Language File
  RegisterFunction("lang",          AROMA_LANG);           //-- Get Language Words
  //-- VARIABLE FUNCTIONS
  RegisterFunction("getvar",        AROMA_GETVAR);        //-- GET VARIABLE
  RegisterFunction("setvar",        AROMA_SAVEVAR);       //-- SET VARIABLE
  RegisterFunction("appendvar",     AROMA_SAVEVAR);       //-- APPEND STRING INTO VARIABLE
  RegisterFunction("prependvar",    AROMA_SAVEVAR);       //-- PREPEND STRING INTO VARIABLE
  //-- PROP FUNCTIONS
  RegisterFunction("file_getprop",  AROMA_FILEGETPROP);   //-- GET PROP
  RegisterFunction("prop",          AROMA_FILEGETPROP);   //-- GET PROP FROM AROMA TMP
  RegisterFunction("zipprop",       AROMA_FILEGETPROP);   //-- GET PROP FROM ZIP
  RegisterFunction("resprop",       AROMA_FILEGETPROP);   //-- GET PROP FROM AROMA RESOURCE ZIP
  RegisterFunction("sysprop",       AROMA_RECOVERYPROP);  //-- GET RECOVERY PROP
  RegisterFunction("property_get",  AROMA_RECOVERYPROP);  //-- GET RECOVERY PROP
  //-- FILE FUNCTIONS
  RegisterFunction("writetmpfile",  AROMA_WRITEFILE);     //-- WRITE STRING INTO TEMPORARY FILE
  RegisterFunction("write",         AROMA_WRITEFILE);     //-- WRITE STRING INTO FILESYSTEM
  RegisterFunction("readtmpfile",   AROMA_GETFILE);       //-- READ TEMPORARY FILE AS STRING
  RegisterFunction("read",          AROMA_GETFILE);       //-- READ FILESYSTEM AS STRING
  //-- ZIP HANDLING
  RegisterFunction("ziptotmp",      AROMA_EXTRACT);       //-- EXTRACT ZIP CONTENT INTO TMP
  RegisterFunction("restotmp",      AROMA_EXTRACT);       //-- EXTRACT RES CONTENT INTO TMP
  //-- ZIP CONTENT FUNCTIONS
  RegisterFunction("readfile",      AROMA_ZIPREAD);       //-- [Deprecated] - Renamed to zipread
  RegisterFunction("readfile_aroma", AROMA_RESREAD);      //-- [Deprecated] - Renamed to resread
  RegisterFunction("zipread",       AROMA_ZIPREAD);       //-- Read String From Zip
  RegisterFunction("resread",       AROMA_RESREAD);       //-- Read Strinf From Resource
  //-- EXEC
  RegisterFunction("zipexec",       AROMA_EXEC);          //-- Exec Program From Zip
  RegisterFunction("resexec",       AROMA_EXEC);          //-- Exec Program From Resource
  RegisterFunction("run_program",   AROMA_EXEC);          //-- Run Program/Exec
  RegisterFunction("exec",          AROMA_EXEC);          //-- Run Prohram/Exec
  //-- MAIN UI FUNCTIONS (With Next & Back Buttons)
  RegisterFunction("anisplash",     AROMA_ANISPLASH);     //-- SPLASH SCREEN
  RegisterFunction("splash",        AROMA_SPLASH);        //-- SPLASH SCREEN
  RegisterFunction("checkbox",      AROMA_CHECKBOX);      //-- CHECKBOX
  RegisterFunction("form",          AROMA_CHECKOPT);      //-- CHECKBOX
  RegisterFunction("selectbox",     AROMA_SELECTBOX);     //-- SELECTBOX
  RegisterFunction("textbox",       AROMA_TEXTBOX);       //-- TEXTBOX
  RegisterFunction("viewbox",       AROMA_VIEWBOX);       //-- VIEWBOX
  RegisterFunction("checkviewbox",  AROMA_VIEWBOX);       //-- VIEWBOX
  RegisterFunction("agreebox",      AROMA_TEXTBOX);       //-- AGREEBOX
  RegisterFunction("menubox",       AROMA_MENUBOX);       //-- MENUBOX
  RegisterFunction("slider",        AROMA_SLIDER);        //-- INTERACTIVE SLIDER CONTROL
  RegisterFunction("inputbox",      AROMA_INPUTBOX);      //-- NATIVE TOUCH KEYBOARD INPUT PROMPT
  RegisterFunction("summary",       AROMA_SUMMARY);       //-- MATERIAL 3 PRE-FLASH REVIEW CARD
  RegisterFunction("preset_save",   AROMA_PRESET_SAVE);   //-- EXPORT .anipreset FILE
  RegisterFunction("preset_load",   AROMA_PRESET_LOAD);   //-- RELOAD .anipreset FILE
  RegisterFunction("sound",         AROMA_SOUND);         //-- OPTIONAL NON-BLOCKING UI SOUND
  RegisterFunction("net_status",    AROMA_NET_STATUS);    //-- PROBE NETWORK / USB-C LAN STATUS
  RegisterFunction("require_network", AROMA_REQUIRE_NETWORK); //-- REQUIRE ONLINE (USB-C LAN OR BOOTMODE=1)
  RegisterFunction("handover_to_recovery", AROMA_HANDOVER_TO_RECOVERY); //-- STAGE PRESET + ORS & REBOOT TO RECOVERY
  RegisterFunction("live_appearance", AROMA_LIVE_APPEARANCE); //-- STAY-OPEN LIVE THEME/ACCENT/FONT/TRANSITION PICKER
  //-- INSTALL UI
  RegisterFunction("install",       AROMA_INSTALL);       //-- START INSTALLATION PROCCESS
  RegisterFunction("filemanager",   AROMA_FILEMANAGER);   //-- INTEGRATED FILE & MODULE MANAGER
  //-- DIALOG UI FUNCTIONS
  RegisterFunction("alert",         AROMA_ALERT);         //-- ALERT DIALOG
  RegisterFunction("textdialog",    AROMA_TEXTDIALOG);    //-- TEXT DIALOG
  RegisterFunction("confirm",       AROMA_CONFIRM);       //-- CONFIRM DIALOG
  //-- DISK INFO FUNCTIONS
  RegisterFunction("getdisksize",         AROMA_GETPART); //-- GET DISK SIZE
  RegisterFunction("getdiskfree",         AROMA_GETPART); //-- GET DISK FREE
  RegisterFunction("getdiskusedpercent",  AROMA_GETPART); //-- GET DISKUSAGE AS PERCENTAGE
  //-- COMPARISON & MATH
  RegisterFunction("cmp", AROMA_CMP);                     //-- COMPARE INTEGER
  RegisterFunction("cal", AROMA_CAL);                     //-- CALCULATE INTEGER
  RegisterFunction("iif", AROMA_IIF);                     //-- INLINE IF
  //-- ETC
  RegisterFunction("exit",          AROMA_EXIT);          //-- TERMINATE PROCCESS
  RegisterFunction("pleasewait",    AROMA_PLEASEWAIT);    //-- SHOW WAIT SCREEN
  RegisterFunction("reboot",        AROMA_REBOOT);        //-- REBOOT DEVICE
  //-- SEQUENCES
  RegisterFunction("back",          AROMA_BACK);          //-- BACK TO PREVIOUS WIZARD
  RegisterFunction("goto",          AROMA_GOTO);          //-- Go To Section
  RegisterFunction("gotolabel",     AROMA_GOLABEL);        //-- Get Current Position
  //-- INCLUDE & DECLARATIVE WIZARD
  RegisterFunction("include",        AROMA_INCLUDE);        //-- INCLUDE SCRIPT
  RegisterFunction("eval",            AROMA_EVAL);          //-- EVAL SCRIPT
  RegisterFunction("wizard",          AROMA_WIZARD);        //-- DECLARATIVE JSON WIZARD
}

/************************************[ START AND PARSE SCRIPT ]************************************/

//*
//* AROMA PARSING & PROCCESSING SCRIPT
//*
byte aui_start() {
  //-- CLEANUP THEME SLOTS
  int i = 0;
  for (i = 0; i < AROMA_THEME_CNT; i++) {
    acfg()->theme[i] = NULL;
    acfg()->theme_9p[i] = 0;
  }

  //-- AUTO-DETECT DECLARATIVE WIZARD MODE (ani-wizard.json)
  const char * wiz_path = NULL;
  if (az_entry_exists(AROMA_WIZARD_JSON)) {
    wiz_path = AROMA_WIZARD_JSON;
  } else if (az_entry_exists(AROMA_WIZARD_JSON_ALT)) {
    wiz_path = AROMA_WIZARD_JSON_ALT;
  }
  if (wiz_path != NULL) {
    if (!a_volkey_mode()) {
      ag_canvas(&aui_bg, agw(), agh());
      ag_canvas(&aui_win_bg, agw(), agh());
    }
    aparse_installpos = 0;
    acfg_init();
    ani_settings_load();
    aui_isbgredraw = 1;
    if (aroma_has_user_theme) {
      snprintf(aroma_theme_request, 64, "%s", aroma_user_theme);
    } else {
      snprintf(aroma_theme_request, 64, "amoled");
    }
    aroma_theme_new_request = 1;

    byte wiz_res = aui_wizard_run_zip(wiz_path);

    if (!a_volkey_mode()) {
      aui_release_cached_icons();
      ag_ccanvas(&aui_win_bg);
      ag_ccanvas(&aui_bg);
    }
    alang_release();
    atheme_releaseall();
    return wiz_res;
  }

  //-- LOAD CLASSIC EDIFY CONFIG SCRIPT (100% BACKWARDS COMPATIBLE)
  AZMEM script_installer;
  
  if (!az_readmem(&script_installer, AROMA_CFG, 0)) {
    return 0;
  }
  
  char * script_data = script_installer.data;
  
  if (script_installer.sz > 3) {
    //-- Check UTF-8 File Header
    if ((script_data[0] == 0xEF) &&
        (script_data[1] == 0xBB) &&
        (script_data[2] == 0xBF)) {
      script_data += 3;
      LOGS("aroma-config was UTF-8\n");
    }
  }
  
  //-- EDIFY REGISTRATION:
  RegisterBuiltins();
  RegisterAroma();
  FinishRegistration();
  //-- PARSE CONFIG SCRIPT
  aui_strip_cr(script_data);
  Expr * root;
  int error_count = 0;
  yy_scan_string(script_data);
  int error = yyparse(&root, &error_count);
  
  if (error != 0 || error_count > 0) {
    vibrate(50);
    fprintf(apipe(), "ui_print\n");
    fprintf(apipe(), "ui_print SYNTAX ERROR!!! aroma-config on line %d col %d\n", yyErrLine(), yyErrCol());
    fprintf(apipe(), "ui_print\n");
    usleep(200000);
    vibrate(50);
    return 0;
  }
  
  //-- EVALUATE CONFIG SCRIPT
  State state;
  state.cookie = NULL;
  state.script = script_data;
  state.errmsg = NULL;
  char * result = NULL;
  //-- EVALUATE & TEST FOR BACK ACTIONS
  if (!a_volkey_mode()) {
    ag_canvas(&aui_bg, agw(), agh());
    ag_canvas(&aui_win_bg, agw(), agh());
  }
  aparse_installpos = 0;
  //-- Init Config, Fonts & Persistent User Preferences (.aroma-next.conf)
  acfg_init();
  ani_settings_load();
  
  do {
    alang_release();
    aui_isbgredraw = 1;
    
    if (result != NULL) {
      free(result);
    }
    
    if (aparse_isback) {
      aparse_is_back_request = 1;
    }
    
    aparse_history_pos  = 0;
    aparse_isback       = 0;
    aparse_current_position = 0;
    if (aroma_has_user_theme) {
      snprintf(aroma_theme_request, 64, "%s", aroma_user_theme);
    }
    else {
      snprintf(aroma_theme_request, 64, "");
    }
    aroma_theme_new_request = 1;
    result = Evaluate(&state, root);
  }
  while (aparse_isback);
  
  if (!a_volkey_mode()) {
    aui_release_cached_icons();
    ag_ccanvas(&aui_win_bg);
    ag_ccanvas(&aui_bg);
  }
  
  //-- CLEANUP & ERROR HANDLER
  FreeExpr(root);
  if (result == NULL) {
    byte res = 0;
    
    if (state.errmsg == NULL) {
      if (!a_volkey_install_stopped() && !a_reboot_pending()) {
        if (a_volkey_mode()) {
          avk_print_lines("AROMA Installer Terminated...");
        }
        else {
          fprintf(apipe(), "ui_print AROMA Installer Terminated...\nui_print\n");
        }
      }
      res = 1;
    }
    else {
      if (a_volkey_mode()) {
        avk_printf("ERROR!!! aroma-config: %s", state.errmsg);
      }
      else {
        vibrate(50);
        fprintf(apipe(), "ui_print ERROR!!! aroma-config: %s\nui_print\n", state.errmsg);
        usleep(200000);
        vibrate(50);
      }
    }
    
    free(script_installer.data);
    free(state.errmsg);
    alang_release();
    atheme_releaseall();
    return res;
  }
  else {
    free(script_installer.data);
    free(result);
  }
  
  alang_release();
  atheme_releaseall();
  return 1;
}
