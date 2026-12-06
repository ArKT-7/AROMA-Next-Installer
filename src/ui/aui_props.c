/*
 * AROMA-Next UI: Prop/Var/File/Exec/Net/Handover Edify Built-ins
 */
#include "aui_internal.h"

char * aui_readfromfs(char * name) {
  char * buffer = NULL;
  struct stat st;
  
  if (stat(name, &st) < 0) {
    return NULL;
  }
  
  if (st.st_size > MAX_FILE_GETPROP_SIZE) {
    return NULL;
  }
  
  buffer = malloc(st.st_size + 1);
  
  if (buffer == NULL) {
    goto done;
  }
  
  FILE * f = fopen(name, "rb");
  
  if (f == NULL) {
    goto done;
  }
  
  if (fread(buffer, 1, st.st_size, f) != st.st_size) {
    fclose(f);
    goto done;
  }
  
  buffer[st.st_size] = '\0';
  fclose(f);
  return buffer;
done:
  free(buffer);
  return NULL;
}

//*
//* Write Strings into file
//*
void aui_writetofs(char * name, char * value) {
  FILE * fp = fopen(name, "wb");
  
  if (fp != NULL) {
    fwrite(value, 1, strlen(value), fp);
    fclose(fp);
  }
}

//*
//* Read Strings From Temporary File
//*
char * aui_readfromtmp(char * name) {
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, name);
  return aui_readfromfs(path);
}

//*
//* Write Strings From Temporary File
//*
void aui_writetotmp(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_TMP, name);
  aui_writetofs(path, value);
}

//*
//* Read Strings From ZIP
//*
char * aui_readfromzip(char * name) {
  AZMEM filedata;
  
  if (!az_readmem(&filedata, name, 0)) {
    return NULL;
  }
  
  return filedata.data;
}

//*
//* Parse PROP String
//*
char * aui_parsepropstring(char * bf, char * key) {
  char * result = NULL;
  
  if (bf == NULL) {
    return result;
  }
  
  char * buffer = strdup(bf);
  char * line = strtok(buffer, "\n");
  
  do {
    while (*line && isspace(*line)) {
      ++line;
    }
    
    if (*line == '\0' || *line == '#') {
      continue;
    }
    
    char * equal = strchr(line, '=');
    
    if (equal == NULL) {
      goto done;
    }
    
    char * key_end = equal - 1;
    
    while (key_end > line && isspace(*key_end)) {
      --key_end;
    }
    
    key_end[1] = '\0';
    
    if (strcmp(key, line) != 0) {
      continue;
    }
    
    char * val_start = equal + 1;
    
    while (*val_start && isspace(*val_start)) {
      ++val_start;
    }
    
    char * val_end = val_start + strlen(val_start) - 1;
    
    while (val_end > val_start && isspace(*val_end)) {
      --val_end;
    }
    
    val_end[1] = '\0';
    result = strdup(val_start);
    break;
  }
  while ((line = strtok(NULL, "\n")));
  
  free(buffer);
done:
  return result;
}

//*
//* Parse PROP Files
//*
char * aui_parseprop(char * filename, char * key) {
  char * buffer = aui_readfromfs(filename);
  char * result = aui_parsepropstring(buffer, key);
  free(buffer);
  return result;
}

//*
//* Parse PROP from ZIP
//*
char * aui_parsepropzip(char * filename, char * key) {
  char * buffer = aui_readfromzip(filename);
  char * result = aui_parsepropstring(buffer, key);
  free(buffer);
  return result;
}

//*
//* Read Variable
//*
char * aui_getvar(char * name) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  return aui_readfromfs(path);
}

//*
//* Set Variable
//*
void aui_setvar(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  aui_writetofs(path, value);
}

//*
//* Append Variable
//*
void aui_appendvar(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  FILE * fp = fopen(path, "ab");
  
  if (fp != NULL) {
    fwrite(value, 1, strlen(value), fp);
    fclose(fp);
  }
}

//*
//* Delete Variable
//*
void aui_delvar(char * name) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  unlink(path);
}

//*
//* Prepend Variable
//*
void aui_prependvar(char * name, char * value) {
  char path[256];
  snprintf(path, 256, "%s/.__%s.var", AROMA_TMP, name);
  char * buf = aui_getvar(name);
  FILE * fp = fopen(path, "wb");
  
  if (fp != NULL) {
    fwrite(value, 1, strlen(value), fp);
    
    if (buf != NULL) {
      fwrite(buf, 1, strlen(buf), fp);
    }
    
    fclose(fp);
  }
  
  if (buf != NULL) {
    free(buf);
  }
}

//*
//* Set Colorset From Prop String
//*
void aui_setthemecolor(char * prop, char * key, color * cl) {
  char * val = aui_parsepropstring(prop, key);
  
  if (val != NULL) {
    cl[0] = strtocolor(val);
    free(val);
  }
}
//*
//* Set Drawing Config From Prop String
//*
void aui_setthemeconfig(char * prop, char * key, byte * b) {
  char * val = aui_parsepropstring(prop, key);
  
  if (val != NULL) {
    b[0] = (byte) min(atoi(val), 255);
    free(val);
  }
}

/************************************[ AROMA EDIFY HANDLERS ]************************************/
//*
//* loadtruefont
//*

Value * AROMA_FONT(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (fonttype, fontpath, size), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    return StringValue(strdup(""));
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  /*
  char zpath[256];
  if (strcmp(name,"fontresload")==0)
    snprintf(zpath,256,"%s/",AROMA_DIR);
  else
    snprintf(zpath,256,"%s","");
  
  int size = atoi(args[2]);
  if (args[0][0]=='0'){
    request_font_change(0,size,zpath);
    if (!ag_loadsmallfont(args[1], size, zpath))
      ag_loadsmallfont("fonts/small",0,NULL);
  }
  else{
    if (!ag_loadbigfont(args[1], size, zpath))
      ag_loadbigfont("fonts/big",0,NULL);
  }
  */
  int size = atoi(args[2]);
  byte isbig = (args[0][0] == '0') ? 0 : 1;
  byte isres = (strcmp(name, "fontresload") == 0) ? 1 : 0;
  if (aroma_has_user_font) {
    char spec[256];
    snprintf(spec, sizeof(spec), "ttf/%s;ttf/DroidSansFallback.ttf;", aroma_user_font_file);
    request_font_change(isbig, size, spec, 1);
  }
  else {
    aui_detect_font_id(args[1]);
    request_font_change(isbig, size, args[1], isres);
  }
  //-- Release Arguments
  _FREEARGS();
  aui_isbgredraw = 1;
  //-- Return
  return StringValue(strdup(""));
}

//*
//* set_theme
//*
Value * AROMA_THEME(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (themename), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    return StringValue(strdup(""));
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Request Theme Change (unless overridden via 3-dot menu theme picker)
  if (!aroma_has_user_theme) {
    snprintf(aroma_theme_request, 64, "%s", args[0]);
    aroma_theme_new_request = 1;
    aui_isbgredraw = 1;
  }
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* package_extract
//*
Value * AROMA_EXTRACT(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (zip_path, destination), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  byte res = 0;
  char dpath[256];
  snprintf(dpath, 256, "%s/%s", AROMA_TMP, args[1]);
  
  if (strcmp("ziptotmp", name) == 0) {
    res = az_extract(args[0], dpath);
  }
  else if (strcmp("restotmp", name) == 0) {
    char zpath[256];
    snprintf(zpath, 256, "%s/%s", AROMA_DIR, args[0]);
    res = az_extract(zpath, dpath);
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (res) {
    return StringValue(strdup("1"));
  }
  
  return StringValue(strdup(""));
}

//*
//* file_getprop, prop
//*
Value * AROMA_FILEGETPROP(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (path, key), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Parse The Prop
  char * result;
  
  if (strcmp(name, "file_getprop") == 0) {
    result = aui_parseprop(args[0], args[1]);
  }
  else if (strcmp(name, "prop") == 0) {
    char path[256];
    snprintf(path, 256, "%s/%s", AROMA_TMP, args[0]);
    result = aui_parseprop(path, args[1]);
  }
  else if (strcmp(name, "zipprop") == 0) {
    result = aui_parsepropzip(args[0], args[1]);
  }
  else if (strcmp(name, "resprop") == 0) {
    char path[256];
    snprintf(path, 256, "%s/%s", AROMA_DIR, args[0]);
    result = aui_parsepropzip(path, args[1]);
  }
  
  if (result == NULL) {
    result = strdup("");
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(result);
}

//*
//* sysprop, property_get
//*
Value * AROMA_RECOVERYPROP(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (key), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Parse The Prop
  char * result = aui_parseprop("/default.prop", args[0]);
  
  if (result == NULL) {
    result = strdup("");
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(result);
}

//*
//* zipread, readfile
//*
Value * AROMA_ZIPREAD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (zip entry path), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Read From Zip
  char * buf = aui_readfromzip(args[0]);
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (buf != NULL) {
    return StringValue(buf);
  }
  
  return StringValue(strdup(""));
}

//*
//* resread, readfile_aroma
//*
Value * AROMA_RESREAD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (zip entry path in aroma dir), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Create Path Into Resource Dir
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_DIR, args[0]);
  //-- Read From Zip
  char * buf = aui_readfromzip(path);
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (buf != NULL) {
    return StringValue(buf);
  }
  
  return StringValue(strdup(""));
}


//*
//* pleasewait
//*


Value * AROMA_PLEASEWAIT(const char * name, State * state, int argc, Expr * argv[]) {
  int func_pos = ++aparse_current_position;
  
  if (func_pos < aparse_startpos) {
    return StringValue(strdup(""));
  }
  
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (wait text), got %d", name, argc);
  }
  
  //-- Get Arguments
  _INITARGS();
  if (a_volkey_mode()) {
    avk_printf("  ... %s", args[0]);
    _FREEARGS();
    return StringValue(strdup(""));
  }
  //-- Ensure theme & fonts are loaded before rendering busy overlay (prevents deadlock before first screen)
  aui_ensure_ready();
  //-- Set Busy Text
  char txt[128];
  snprintf(txt, sizeof(txt), "%s", args[0]);
  ag_setbusy_withtext(txt);
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* writetmpfile, write
//*
Value * AROMA_WRITEFILE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (filename, value), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  
  if (strcmp(name, "writetmpfile") == 0) {
    //-- Write String Into TMP File
    aui_writetotmp(args[0], args[1]);
  }
  else if (strcmp(name, "write") == 0) {
    //-- Write String Into Filesystem
    aui_writetofs(args[0], args[1]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* readtmpfile, read
//*
Value * AROMA_GETFILE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (filename), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  char * result = NULL;
  
  if (strcmp(name, "readtmpfile") == 0) {
    //-- Read String from TMP File
    result = aui_readfromtmp(args[0]);
  }
  else if (strcmp(name, "read") == 0) {
    //-- Read String from Filesystem
    result = aui_readfromfs(args[0]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (result != NULL) {
    return StringValue(result);
  }
  
  return StringValue(strdup(""));
}

//*
//* getvar
//*
Value * AROMA_GETVAR(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (variable name), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Get Result
  char * result = aui_getvar(args[0]);
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (result != NULL) {
    return StringValue(result);
  }
  
  return StringValue(strdup(""));
}

//*
//* setvar, appendvar, prependvar
//*
Value * AROMA_SAVEVAR(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (variable name, value), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  
  //-- Save Variable
  if (strcmp(name, "setvar") == 0) {
    //-- setvar
    aui_setvar(args[0], args[1]);
  }
  else if (strcmp(name, "appendvar") == 0) {
    //-- appendvar
    aui_appendvar(args[0], args[1]);
  }
  else if (strcmp(name, "prependvar") == 0) {
    //-- prependvar
    aui_prependvar(args[0], args[1]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}

//*
//* cmp
//*
Value * AROMA_CMP(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (val1, logic, val2), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  byte ret = 0;
  long val1 = atol(args[0]);
  long val2 = atol(args[2]);
  
  //-- Compare
  if (strcmp(args[1], "==") == 0) {
    ret = (val1 == val2) ? 1 : 0;
  }
  else if (strcmp(args[1], ">") == 0) {
    ret = (val1 > val2) ? 1 : 0;
  }
  else if (strcmp(args[1], "<") == 0) {
    ret = (val1 < val2) ? 1 : 0;
  }
  else if (strcmp(args[1], ">=") == 0) {
    ret = (val1 >= val2) ? 1 : 0;
  }
  else if (strcmp(args[1], "<=") == 0) {
    ret = (val1 <= val2) ? 1 : 0;
  }
  else if (strcmp(args[1], "!=") == 0) {
    ret = (val1 != val2) ? 1 : 0;
  }
  
  //-- Release Arguments
  _FREEARGS();
  
  //-- Return
  if (ret) {
    return StringValue(strdup("1"));
  }
  
  return StringValue(strdup(""));
}

//*
//* cal
//*
Value * AROMA_CAL(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (val1, operator, val2), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  long ret = 0;
  long val1 = atol(args[0]);
  long val2 = atol(args[2]);
  
  //-- Calculating
  if (strcmp(args[1], "+") == 0) {
    ret = val1 + val2;
  }
  else if (strcmp(args[1], "-") == 0) {
    ret = val1 - val2;
  }
  else if (strcmp(args[1], "*") == 0) {
    ret = val1 * val2;
  }
  else if (strcmp(args[1], "/") == 0) {
    ret = val1 / val2;
  }
  else if (strcmp(args[1], "\%") == 0) {
    ret = val1 % val2;
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  char retstr[64];
  snprintf(retstr, 64, "%ld", ret);
  return StringValue(strdup(retstr));
}

//*
//* iif
//*
Value * AROMA_IIF(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 3) {
    return ErrorAbort(state, "%s() expects 3 args (logic, trueval, falseval), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Compare
  char * ret = NULL;
  
  if (args[0][0] == '\0') {
    ret = strdup(args[2]);
  }
  else {
    ret = strdup(args[1]);
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(ret);
}

//*
//* calibrate
//*
Value * AROMA_CALIBRATE(const char * name, State * state, int argc, Expr * argv[]) {
  /*
    if ((argc != 4)&&(argc != 5)) {
      return ErrorAbort(state, "%s() expects 4 or 5 args (div-x, add-x, div-y, add-y, usehack), got %d", name, argc);
    }
  
    //-- This is Busy Function
    ag_setbusy();
  
    //-- Get Arguments
    _INITARGS();
  
    //-- Use Touch Screen Hack, for device without touch-up event
    if (argc==5){
      if (strcmp(args[4],"yes")==0)
        atouch_sethack(1);
      else
        atouch_sethack(0);
    }else
      atouch_sethack(0);
  
    //-- Set Calibration Data
    atouch_set_calibrate((float) strtof(args[0],NULL),atoi(args[1]),(float) strtof(args[2],NULL),atoi(args[3]));
  
    //-- Release Arguments
    _FREEARGS();
  */
  //-- Return
  return StringValue(strdup(""));
}

//*
//* calibrate_matrix
//*
Value * AROMA_CALIBRATE_MATRIX(const char * name, State * state, int argc, Expr * argv[]) {
  /*
    if (argc != 8) {
      return ErrorAbort(state, "%s() expects 8 args, got %d", name, argc);
    }
  
    //-- This is Busy Function
    ag_setbusy();
  
    //-- Get Arguments
    _INITARGS();
  
    AW_CALIBMATRIX matrix;
  	matrix.An = (float)strtof(args[0], NULL);
  	matrix.Bn = (float)strtof(args[1], NULL);
  	matrix.Cn = (float)strtof(args[2], NULL);
  	matrix.Dn = (float)strtof(args[3], NULL);
  	matrix.En = (float)strtof(args[4], NULL);
  	matrix.Fn = (float)strtof(args[5], NULL);
  	matrix.Divider = (float)strtof(args[6], NULL);
  	byte usealt = (byte) atoi(args[7]);
  	atouch_matrix_calibrate(&matrix);
  	atouch_sethack(usealt);
  
    //-- Release Arguments
    _FREEARGS();
  */
  //-- Return
  return StringValue(strdup(""));
}

//*
//* setcolor
//*
Value * AROMA_SETCOLOR(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (color type, hexcolor in string), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert String into Color
  color cl = strtocolor(args[1]);
  
  //-- Set Color Property
  if      (strcmp(args[0], "winbg") == 0) {
    acfg()->winbg = cl;
  }
  else if (strcmp(args[0], "winbg_g") == 0) {
    acfg()->winbg_g = cl;
  }
  else if (strcmp(args[0], "winfg") == 0) {
    acfg()->winfg = cl;
  }
  else if (strcmp(args[0], "winfg_gray") == 0) {
    acfg()->winfg_gray = cl;
  }
  else if (strcmp(args[0], "dialogbg") == 0) {
    acfg()->dialogbg = cl;
  }
  else if (strcmp(args[0], "dialogbg_g") == 0) {
    acfg()->dialogbg_g = cl;
  }
  else if (strcmp(args[0], "dialogfg") == 0) {
    acfg()->dialogfg = cl;
  }
  else if (strcmp(args[0], "textbg") == 0) {
    acfg()->textbg = cl;
  }
  else if (strcmp(args[0], "textfg") == 0) {
    acfg()->textfg = cl;
  }
  else if (strcmp(args[0], "textfg_gray") == 0) {
    acfg()->textfg_gray = cl;
  }
  else if (strcmp(args[0], "controlbg") == 0) {
    acfg()->controlbg = cl;
  }
  else if (strcmp(args[0], "controlbg_g") == 0) {
    acfg()->controlbg_g = cl;
  }
  else if (strcmp(args[0], "controlfg") == 0) {
    acfg()->controlfg = cl;
  }
  else if (strcmp(args[0], "selectbg") == 0) {
    acfg()->selectbg = cl;
  }
  else if (strcmp(args[0], "selectbg_g") == 0) {
    acfg()->selectbg_g = cl;
  }
  else if (strcmp(args[0], "selectfg") == 0) {
    acfg()->selectfg = cl;
  }
  else if (strcmp(args[0], "titlebg") == 0) {
    acfg()->titlebg = cl;
  }
  else if (strcmp(args[0], "titlebg_g") == 0) {
    acfg()->titlebg_g = cl;
  }
  else if (strcmp(args[0], "titlefg") == 0) {
    acfg()->titlefg = cl;
  }
  else if (strcmp(args[0], "dlgtitlebg") == 0) {
    acfg()->dlgtitlebg = cl;
  }
  else if (strcmp(args[0], "dlgtitlebg_g") == 0) {
    acfg()->dlgtitlebg_g = cl;
  }
  else if (strcmp(args[0], "dlgtitlefg") == 0) {
    acfg()->dlgtitlefg = cl;
  }
  else if (strcmp(args[0], "scrollbar") == 0) {
    acfg()->scrollbar = cl;
  }
  else if (strcmp(args[0], "navbg") == 0) {
    acfg()->navbg = cl;
  }
  else if (strcmp(args[0], "navbg_g") == 0) {
    acfg()->navbg_g = cl;
  }
  else if (strcmp(args[0], "border") == 0) {
    acfg()->border = cl;
  }
  else if (strcmp(args[0], "border_g") == 0) {
    acfg()->border_g = cl;
  }
  else if (strcmp(args[0], "progressglow") == 0) {
    acfg()->progressglow = cl;
  }
  
  //-- Background Should Be Redrawed
  aui_isbgredraw = 1;
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}


//*
//* ini_get
//*
Value * AROMA_INI_GET(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (config name), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  char retval[128];
  memset(retval, 0, 128);
  
  //-- Set Property
  if (strcmp(args[0], "roundsize") == 0) {
    snprintf(retval, 128, "%i", acfg()->roundsz);
  }
  else if (strcmp(args[0], "transition") == 0) {
    snprintf(retval, 128, "%s", aui_get_user_transition());
  }
  else if (strcmp(args[0], "net_iface") == 0) {
    snprintf(retval, 128, "%s", ani_net_last_iface());
  }
  else if (strcmp(args[0], "net_detail") == 0) {
    snprintf(retval, 128, "%s", ani_net_last_detail());
  }
  else if (strcmp(args[0], "haptics") == 0) {
    snprintf(retval, 128, "%d", ani_settings_get_haptics() ? 1 : 0);
  }
  else if (strcmp(args[0], "sound") == 0) {
    snprintf(retval, 128, "%d", ani_settings_get_sound() ? 1 : 0);
  }
  else if (strcmp(args[0], "sound_pack") == 0) {
    snprintf(retval, 128, "%s", ani_settings_get_sound() ? ani_settings_get_sound_pack() : "silent");
  }
  else if (strcmp(args[0], "touch_rot") == 0) {
    snprintf(retval, 128, "%d", ani_settings_get_touch_rot());
  }
  else if (strcmp(args[0], "button_roundsize") == 0) {
    snprintf(retval, 128, "%i", acfg()->btnroundsz);
  }
  else if (strcmp(args[0], "window_roundsize") == 0) {
    snprintf(retval, 128, "%i", acfg()->winroundsz);
  }
  else if (strcmp(args[0], "transition_frame") == 0) {
    snprintf(retval, 128, "%i", acfg()->fadeframes);
  }
  else if (strcmp(args[0], "vibrate") == 0) {
    snprintf(retval, 128, "%i", acfg()->vibrate);
  }
  else if (strcmp(args[0], "icon_next") == 0) {
    snprintf(retval, 128, "%s", acfg()->icon_next);
  }
  else if (strcmp(args[0], "icon_back") == 0) {
    snprintf(retval, 128, "%s", acfg()->icon_back);
  }
  else if (strcmp(args[0], "volkey") == 0) {
    snprintf(retval, 128, "%s", a_volkey_mode() ? "1" : "0");
  }
  else if (strcmp(args[0], "android_gui") == 0) {
    snprintf(retval, 128, "%s", (ag_backend() == 3) ? "1" : "0");
  }
  else if (strcmp(args[0], "bootmode") == 0) {
    snprintf(retval, 128, "%s", (ag_backend() == 3 || ag_android_is_booted_env()) ? "1" : "0");
  }
  else if (strcmp(args[0], "accent") == 0) {
    snprintf(retval, 128, "%s", aui_get_user_accent());
  }
  else if (strcmp(args[0], "theme") == 0) {
    const char * t = acfg()->themename[0] ? acfg()->themename : aroma_theme_request;
    snprintf(retval, 128, "%s", t[0] ? t : "generic");
  }
  else if (strcmp(args[0], "slot") == 0) {
    aui_get_slot_suffix(retval, sizeof(retval));
  }
  else if (strcmp(args[0], "text_ok") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_ok);
  }
  else if (strcmp(args[0], "text_next") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_next);
  }
  else if (strcmp(args[0], "text_back") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_back);
  }
  else if (strcmp(args[0], "text_yes") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_yes);
  }
  else if (strcmp(args[0], "text_no") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_no);
  }
  else if (strcmp(args[0], "text_about") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_about);
  }
  else if (strcmp(args[0], "text_calibrating") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_calibrating);
  }
  else if (strcmp(args[0], "text_quit") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_quit);
  }
  else if (strcmp(args[0], "text_quit_msg") == 0) {
    snprintf(retval, 128, "%s", acfg()->text_quit_msg);
  }
  else if (strcmp(args[0], "rom_name") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_name);
  }
  else if (strcmp(args[0], "rom_version") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_version);
  }
  else if (strcmp(args[0], "rom_author") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_author);
  }
  else if (strcmp(args[0], "rom_device") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_device);
  }
  else if (strcmp(args[0], "rom_date") == 0) {
    snprintf(retval, 128, "%s", acfg()->rom_date);
  }
  else if (strcmp(args[0], "customkeycode_up") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_up);
  }
  else if (strcmp(args[0], "customkeycode_down") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_down);
  }
  else if (strcmp(args[0], "customkeycode_select") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_select);
  }
  else if (strcmp(args[0], "customkeycode_back") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_back);
  }
  else if (strcmp(args[0], "customkeycode_menu") == 0) {
    snprintf(retval, 128, "%i", acfg()->ckey_menu);
  }
  else if (strcmp(args[0], "dp") == 0) {
    snprintf(retval, 128, "%i", agdp());
  }
  
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(retval));
}

//*
//* ini_set
//*
Value * AROMA_INI_SET(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 args (config name, config value in string), got %d", name, argc);
  }
  
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Convert Arguments
  byte valint = (byte) min(atoi(args[1]), 255);
  int  valkey = (int) atoi(args[1]);
  
  //-- Set Property
  if      (strcmp(args[0], "roundsize") == 0) {
    acfg()->roundsz = valint;
  }
  else if (strcmp(args[0], "button_roundsize") == 0) {
    acfg()->btnroundsz = valint;
  }
  else if (strcmp(args[0], "window_roundsize") == 0) {
    acfg()->winroundsz = valint;
  }
  else if (strcmp(args[0], "vibrate") == 0) {
    if (valint > 10) {
      valint = 10;
    }
    else if (valint < 0) {
      valint = 0;
    }
    
    acfg()->vibrate = valint;
    set_vibrate_rate(acfg()->vibrate);
  }
  else if (strcmp(args[0], "transition") == 0) {
    if (!aroma_has_user_transition) {
      if (strcmp(args[1], "slide") == 0)      transition_style = 0;
      else if (strcmp(args[1], "stack") == 0) transition_style = 4;
      else if (strcmp(args[1], "fade") == 0)  transition_style = 8;
      else if (strcmp(args[1], "zoom") == 0)  transition_style = 10;
      else if (strcmp(args[1], "none") == 0)  transition_style = 12;
    }
  }
  else if (strcmp(args[0], "icon_next") == 0) {
    snprintf(acfg()->icon_next, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "icon_back") == 0) {
    snprintf(acfg()->icon_back, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "transition_frame") == 0) {
    acfg()->fadeframes = valint;
  }
  else if (strcmp(args[0], "text_ok") == 0) {
    snprintf(acfg()->text_ok, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_next") == 0) {
    snprintf(acfg()->text_next, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_back") == 0) {
    snprintf(acfg()->text_back, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_yes") == 0) {
    snprintf(acfg()->text_yes, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_no") == 0) {
    snprintf(acfg()->text_no, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_about") == 0) {
    snprintf(acfg()->text_about, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_calibrating") == 0) {
    snprintf(acfg()->text_calibrating, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_quit") == 0) {
    snprintf(acfg()->text_quit, 64, "%s", args[1]);
  }
  else if (strcmp(args[0], "text_quit_msg") == 0) {
    snprintf(acfg()->text_quit_msg, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_name") == 0) {
    snprintf(acfg()->rom_name, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_version") == 0) {
    snprintf(acfg()->rom_version, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_author") == 0) {
    snprintf(acfg()->rom_author, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_device") == 0) {
    snprintf(acfg()->rom_device, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "rom_date") == 0) {
    snprintf(acfg()->rom_date, 128, "%s", args[1]);
  }
  else if (strcmp(args[0], "customkeycode_up") == 0) {
    acfg()->ckey_up = valkey;
  }
  else if (strcmp(args[0], "customkeycode_down") == 0) {
    acfg()->ckey_down = valkey;
  }
  else if (strcmp(args[0], "customkeycode_select") == 0) {
    acfg()->ckey_select = valkey;
  }
  else if (strcmp(args[0], "customkeycode_back") == 0) {
    acfg()->ckey_back = valkey;
  }
  else if (strcmp(args[0], "customkeycode_menu") == 0) {
    acfg()->ckey_menu = valkey;
  }
  //-- Force Color Space
  else if (strcmp(args[0], "force_colorspace") == 0) {
    if (strcasecmp(args[1], "rgba") == 0) {
      ag_changecolorspace(0, 8, 16, 24);
    }
    else if (strcasecmp(args[1], "abgr") == 0) {
      ag_changecolorspace(24, 16, 8, 0);
    }
    else if (strcasecmp(args[1], "argb") == 0) {
      ag_changecolorspace(8, 16, 24, 0);
    }
    else if (strcasecmp(args[1], "bgra") == 0) {
      ag_changecolorspace(16, 8, 0, 24);
    }
  }
  else if (strcmp(args[0], "dp") == 0) {
    set_agdp(valint);
  }
  
  //-- Background Should Be Redrawed
  aui_isbgredraw = 1;
  //-- Release Arguments
  _FREEARGS();
  //-- Return
  return StringValue(strdup(""));
}


Value * AROMA_GETPART(const char * name, State * state, int argc, Expr * argv[]) {
  byte ispercent = 0;
  
  if (strcmp(name, "getdiskusedpercent") == 0) {
    if (argc != 1) {
      return ErrorAbort(state, "%s() expects 1 args (mountpoint), got %d", name, argc);
    }
    
    ispercent = 1;
  }
  else if ((argc != 1) && (argc != 2)) {
    return ErrorAbort(state, "%s() expects 1 or 2 args (mountpoint [, unit(b,k,m)]), got %d", name, argc);
  }
  
  char retstr[64];
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Get & Set mounted
  unsigned long ret = 0;
  byte valid = 0;
  byte mtd = ismounted(args[0]);
  
  if (!mtd) {
    const char * mount_bins[] = {"/sbin/mount", "/system/bin/mount", "/bin/mount", "/vendor/bin/mount"};
    const char * mbin = mount_bins[0];
    int bi;
    for (bi = 0; bi < 4; bi++) {
      if (file_exists(mount_bins[bi])) {
        mbin = mount_bins[bi];
        break;
      }
    }
    alib_exec((char *) mbin, args[0]);
    
    if (!ismounted(args[0])) {
      _FREEARGS();
      goto done;
    }
  }
  
  int division = 1024 * 1024;
  
  //-- Set UNIT
  if ((ispercent == 0) && (argc == 2)) {
    if (args[1][0] == 'k') {
      division = 1024;
    }
    else if (args[1][0] == 'm') {
      division = 1024 * 1024;
    }
    else if (args[1][0] == 'b') {
      division = 1;
    }
  }
  
  //-- Calculating
  if (ispercent) {
    int pret = alib_diskusage(args[0]);
    
    if (pret >= 0) {
      valid   = 1;
      ret     = pret;
    }
  }
  else if (strcmp(name, "getdisksize") == 0) {
    if (alib_disksize(args[0], &ret, division)) {
      valid = 1;
    }
  }
  else {
    if (alib_diskfree(args[0], &ret, division)) {
      valid = 1;
    }
  }
  
  //-- Unmount if previous was unmounted
  if (!mtd) {
    const char * umount_bins[] = {"/sbin/umount", "/system/bin/umount", "/bin/umount", "/vendor/bin/umount"};
    const char * ubin = umount_bins[0];
    int bi;
    for (bi = 0; bi < 4; bi++) {
      if (file_exists(umount_bins[bi])) {
        ubin = umount_bins[bi];
        break;
      }
    }
    alib_exec((char *) ubin, args[0]);
  }
  
  //-- Release Arguments
  _FREEARGS();
done:

  //-- Finish
  if (valid) {
    snprintf(retstr, 64, "%lu", ret);
  }
  else {
    snprintf(retstr, 64, "-1");
  }
  
  return StringValue(strdup(retstr));
}

//*
//* exit
//*
Value * AROMA_EXEC(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc < 1) {
    return ErrorAbort(state, "%s() expects at least 1 arg", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  int exec_status = -1;
  char status_str[16];
  snprintf(status_str, 16, "-1");
  //-- Get Arguments
  _INITARGS();
  //-- Init Executable
  char path[256];
  byte isremoveexec = 0;
  
  if (strcmp(name, "zipexec") == 0) {
    isremoveexec    = 1;
    snprintf(path, 256, "%s/exec_tmp", AROMA_TMP);
    int res = az_extract(args[0], path);
    
    if (res == 0) {
      _FREEARGS();
      goto done;
    }
  }
  else if (strcmp(name, "resexec") == 0) {
    char zpath[256];
    isremoveexec    = 1;
    snprintf(path, 256, "%s/exec_tmp", AROMA_TMP);
    snprintf(zpath, 256, "%s/%s", AROMA_DIR, args[0]);
    int res = az_extract(zpath, path);
    
    if (res == 0) {
      _FREEARGS();
      goto done;
    }
  }
  else {
    /* On booted Android (BOOTMODE=1), /sbin/sh does not exist; fall back to /system/bin/sh */
    if (strcmp(args[0], "/sbin/sh") == 0 && access("/sbin/sh", X_OK) != 0 && access("/system/bin/sh", X_OK) == 0) {
      snprintf(path, 256, "/system/bin/sh");
    }
    else {
      snprintf(path, 256, "%s", args[0]);
    }
  }
  
  //-- Init Exec CMD & Arguments (rewrite /tmp/aroma/ prefix to runtime AROMA_TMP if different)
  int i         = 0;
  char ** args2  = malloc(sizeof(char *) * (argc + 1));
  char ** arg_dups = calloc((size_t) argc, sizeof(char *));
  args2[0]      = path;
  
  for (i = 1; i < argc; i++) {
    if (strcmp(AROMA_TMP, "/tmp/aroma") != 0 && strncmp(args[i], "/tmp/aroma/", 11) == 0) {
      size_t nlen = strlen(AROMA_TMP) + strlen(args[i] + 10) + 1;
      arg_dups[i] = (char *) malloc(nlen);
      if (arg_dups[i]) {
        snprintf(arg_dups[i], nlen, "%s%s", AROMA_TMP, args[i] + 10);
        args2[i] = arg_dups[i];
      }
      else {
        args2[i] = args[i];
      }
    }
    else {
      args2[i] = args[i];
    }
  }
  
  args2[argc]   = NULL;
  //-- Init PIPE
  int pipefd[2];
  pipe(pipefd);
  //-- FORK & RUN
  pid_t pid = fork();
  
  if (pid == 0) {
    setenv("UPDATE_PACKAGE", getArgv(1), 1);
    setenv("AROMA_TMP", AROMA_TMP, 1);
    setenv("AROMA_VERSION", AROMA_VERSION, 1);
    setenv("AROMA_BUILD", AROMA_BUILD, 1);
    setenv("AROMA_BUILD_CN", AROMA_BUILD_CN, 1);
    setenv("AROMA_NAME", AROMA_NAME, 1);
    setenv("AROMA_COPY", AROMA_COPY, 1);
    dup2(pipefd[1], STDOUT_FILENO);
    dup2(pipefd[1], STDERR_FILENO);
    close(pipefd[0]);
    execv(args2[0], args2);
    _exit(-1);
  }
  
  close(pipefd[1]);
  //-- BUFFER INTO VAR
  aui_setvar("exec_buffer", "");
  char  buf[1024];
  FILE * fc = fdopen(pipefd[0], "r");
  
  while (fgets(buf, sizeof(buf), fc) != NULL) {
    aui_appendvar("exec_buffer", buf);
  }
  
  fclose(fc);
  //-- Get Return Status
  waitpid(pid, &exec_status, 0);
  int exec_rc = WIFEXITED(exec_status) ? WEXITSTATUS(exec_status) : -1;
  snprintf(status_str, 16, "%i", exec_rc);

  //-- Record exec command, exit status, and output in ANI session log
  {
    char cmdline[512];
    size_t pos = (size_t) snprintf(cmdline, sizeof(cmdline), "%s(", name);
    for (i = 0; i < argc && pos + 4 < sizeof(cmdline); i++) {
      pos += (size_t) snprintf(cmdline + pos, sizeof(cmdline) - pos, "%s%s", (i > 0) ? " " : "", args2[i] ? args2[i] : "");
    }
    snprintf(cmdline + pos, sizeof(cmdline) - pos, ") -> exit %d", exec_rc);
    ani_log_append_session("EXEC", cmdline);
    char * ebuf = aui_getvar("exec_buffer");
    if (ebuf && ebuf[0]) {
      if (strlen(ebuf) <= 16384) {
        ani_log_append_session("EXEC_OUT", ebuf);
      }
      else {
        char trunc[512];
        snprintf(trunc, sizeof(trunc), "%.450s\n... (truncated, %zu bytes total)", ebuf, strlen(ebuf));
        ani_log_append_session("EXEC_OUT", trunc);
      }
    }
  }
  for (i = 1; i < argc; i++) {
    free(arg_dups[i]);
  }
  free(arg_dups);
  free(args2);
  
  if (isremoveexec) {
    unlink(path);
  }
  
  //-- Release Arguments
  _FREEARGS();
done:
  //-- Return
  return StringValue(strdup(status_str));
}


//*
//* loadlang
//*
void aui_langloadsave(char * dest, int max, char * key) {
  char * val = alang_get(key);
  
  if (val != NULL) {
    snprintf(dest, max, "%s", val);
  }
}
Value * AROMA_LOADLANG(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (language_file)", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Load Language Data
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_DIR, args[0]);
  byte res = alang_load(path);
  
  //-- Replace Text
  if (res) {
    acfg_reset_text();
    aui_langloadsave(acfg()->text_ok, 64, "text_ok");
    aui_langloadsave(acfg()->text_next, 64, "text_next");
    aui_langloadsave(acfg()->text_back, 64, "text_back");
    aui_langloadsave(acfg()->text_yes, 64, "text_yes");
    aui_langloadsave(acfg()->text_no, 64, "text_no");
    aui_langloadsave(acfg()->text_about, 64, "text_about");
    aui_langloadsave(acfg()->text_calibrating, 64, "text_calibrating");
    aui_langloadsave(acfg()->text_quit, 64, "text_quit");
    aui_langloadsave(acfg()->text_quit_msg, 128, "text_quit_msg");
  }
  
  _FREEARGS();
  return StringValue(strdup(res ? "1" : ""));
}

//*
//* lang
//*
Value * AROMA_LANG(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (words_key)", name);
  }
  
  //-- Set Busy before everythings ready
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  char * out = alang_get(args[0]);
  _FREEARGS();
  return StringValue(strdup((out == NULL) ? "" : out));
}

void aui_strip_cr(char * s) {
  if (!s) return;
  char * r = s;
  char * w = s;
  while (*r) {
    if (*r != '\r') {
      *w++ = *r;
    }
    r++;
  }
  *w = '\0';
}

Value * AROMA_INCLUDE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (include file path in aroma dir), got %d", name, argc);
  }
  
  int func_pos = ++aparse_current_position;
  //-- This is Busy Function
  ag_setbusy();
  //-- Get Arguments
  _INITARGS();
  //-- Create Path Into Resource Dir
  char fname[256];
  snprintf(fname, 256, "%s", args[0]);
  _FREEARGS();
  char path[256];
  snprintf(path, 256, "%s/%s", AROMA_DIR, fname);
  byte show_log = (func_pos > aparse_startpos);
  
  if (show_log) {
    LOGS("# INCLUDE SCRIPT (%s)\n", fname);
  }
  
  //-- Read From Zip
  AZMEM script_installer;
  
  if (!az_readmem(&script_installer, path, 0)) {
    return ErrorAbort(state, "%s() File to include %s not found", name, fname);
  }
  
  char * script_data = script_installer.data;
  
  if (script_installer.sz > 3) {
    //-- Check UTF-8 File Header
    if ((script_data[0] == 0xEF) &&
        (script_data[1] == 0xBB) &&
        (script_data[2] == 0xBF)) {
      script_data += 3;
      
      if (show_log) {
        LOGS("  + %s was UTF-8\n", fname);
      }
    }
  }
  
  //-- PARSE CONFIG SCRIPT
  aui_strip_cr(script_data);
  Expr * root;
  int error_count = 0;
  yy_scan_string(script_data);
  int error = yyparse(&root, &error_count);
  
  if (error != 0 || error_count > 0) {
    free(script_installer.data);
    return ErrorAbort(state, "SYNTAX ERROR in %s on line %d col %d", fname, yyErrLine(), yyErrCol());
  }
  
  //-- EVALUATE CONFIG SCRIPT
  State state_new;
  state_new.cookie = NULL;
  state_new.script = script_data;
  state_new.errmsg = NULL;
  char * result = Evaluate(&state_new, root);
  //-- CLEANUP & ERROR HANDLER
  FreeExpr(root);
  free(script_installer.data);
  
  if (result == NULL) {
    if (state_new.errmsg == NULL) {
      return NULL;
    }
    
    ErrorAbort(state, "%s", state_new.errmsg);
    free(state_new.errmsg);
    return NULL;
  }
  
  return StringValue(result);
}

Value * AROMA_EVAL(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 args (Script to execute), got %d", name, argc);
  }
  
  int func_pos = ++aparse_current_position;
  //-- This is Busy Function
  ag_setbusy();
  byte show_log = (func_pos > aparse_startpos);
  
  if (show_log) {
    LOGS("# EVAL SCRIPT\n");
  }
  
  //-- Get Arguments
  _INITARGS();
  char * script_data = args[0];
  
  if (strlen(script_data) > 3) {
    //-- Check UTF-8 File Header
    if ((script_data[0] == 0xEF) &&
        (script_data[1] == 0xBB) &&
        (script_data[2] == 0xBF)) {
      script_data += 3;
      
      if (show_log) {
        LOGS("  + EVAL SCRIPT was UTF-8\n");
      }
    }
  }
  
  //-- PARSE CONFIG SCRIPT
  aui_strip_cr(script_data);
  Expr * root;
  int error_count = 0;
  yy_scan_string(script_data);
  int error = yyparse(&root, &error_count);
  
  if (error != 0 || error_count > 0) {
    _FREEARGS();
    return ErrorAbort(state, "SYNTAX ERROR in EVAL on line %d col %d", yyErrLine(), yyErrCol());
  }
  
  //-- EVALUATE CONFIG SCRIPT
  State state_new;
  state_new.cookie = NULL;
  state_new.script = script_data;
  state_new.errmsg = NULL;
  char * result = Evaluate(&state_new, root);
  //-- CLEANUP & ERROR HANDLER
  FreeExpr(root);
  _FREEARGS();
  
  if (result == NULL) {
    if (state_new.errmsg == NULL) {
      return NULL;
    }
    
    ErrorAbort(state, "%s", state_new.errmsg);
    free(state_new.errmsg);
    return NULL;
  }
  
  return StringValue(result);
}

//*
//* is_volkey
//*
Value * AROMA_IS_VOLKEY(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 0) {
    return ErrorAbort(state, "%s() expects 0 args, got %d", name, argc);
  }
  return StringValue(strdup(a_volkey_mode() ? "1" : "0"));
}

//*
//* accent
//*
Value * AROMA_ACCENT(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (preset or #RRGGBB), got %d", name, argc);
  }
  ag_setbusy();
  _INITARGS();
  if (!aroma_has_user_accent) {
    snprintf(aroma_user_accent, sizeof(aroma_user_accent), "%s", (args[0] && args[0][0]) ? args[0] : "default");
    aroma_accent_dirty = 1;
    aroma_theme_new_request = 1;
    aui_isbgredraw = 1;
  }
  _FREEARGS();
  return StringValue(strdup(""));
}

//*
//* slider(title, desc, ico, propfile, key, min, max, step, default [, unit])
//*

Value * AROMA_PRESET_SAVE(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) return ErrorAbort(state, "%s() expects 0 or 1 arg ([name]), got %d", name, argc);
  char pname[128] = "default";
  if (argc == 1) {
    char * s = Evaluate(state, argv[0]);
    if (s) { snprintf(pname, sizeof(pname), "%s", s); free(s); }
  }
  int n = ani_preset_save(pname, NULL, 0);
  return StringValue(strdup((n >= 0) ? "1" : "0"));
}

Value * AROMA_PRESET_LOAD(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) return ErrorAbort(state, "%s() expects 0 or 1 arg ([name]), got %d", name, argc);
  char pname[128] = "default";
  if (argc == 1) {
    char * s = Evaluate(state, argv[0]);
    if (s) { snprintf(pname, sizeof(pname), "%s", s); free(s); }
  }
  int n = ani_preset_load(pname, NULL, 0);
  return StringValue(strdup((n > 0) ? "1" : "0"));
}

//*
//* live_appearance(mode, title, desc, ico)
//* mode: "theme" | "accent" | "font" | "transition"
//* Full wizard screen where tapping ANY item previews & applies it LIVE without leaving the screen!
//*

Value * AROMA_SOUND(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 arg (tap|ok|warn|done|wav_path), got %d", name, argc);
  }
  _INITARGS();
  if (!a_volkey_mode()) {
    ani_audio_play(args[0]);
  }
  _FREEARGS();
  return StringValue(strdup(ani_audio_available() ? "1" : "0"));
}

//*
//* net_status() - Probe network / USB-C LAN connectivity ("online" or "offline")
//*
Value * AROMA_NET_STATUS(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) {
    return ErrorAbort(state, "%s() expects 0 or 1 arg (optional try_bringup 0|1), got %d", name, argc);
  }
  byte try_bringup = 1;
  if (argc == 1) {
    _INITARGS();
    if (strcmp(args[0], "0") == 0) try_bringup = 0;
    _FREEARGS();
  }
  if (!a_volkey_mode()) {
    ag_setbusy();
  }
  byte ok = ani_net_probe(try_bringup, NULL, 0);
  return StringValue(strdup(ok ? "online" : "offline"));
}

//*
//* require_network([title [, desc]]) - Ensures internet access (USB-C LAN in Recovery or BOOTMODE=1).
//* If offline in Recovery, warns clearly that USB-C LAN is unavailable and user MUST install in BOOTMODE=1.
//* Returns "1" if online, "0" if aborted/offline.
//*
Value * AROMA_REQUIRE_NETWORK(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 2) {
    return ErrorAbort(state, "%s() expects 0..2 args ([title [, desc]]), got %d", name, argc);
  }
  char title[128] = "Internet Connection Required";
  char extra_desc[384] = "";
  if (argc >= 1) {
    _INITARGS();
    if (args[0] && args[0][0]) snprintf(title, sizeof(title), "%s", args[0]);
    if (argc >= 2 && args[1] && args[1][0]) snprintf(extra_desc, sizeof(extra_desc), "%s", args[1]);
    _FREEARGS();
  }

  if (a_volkey_mode()) {
    if (ani_net_probe(0, NULL, 0)) {
      avk_printf("- Network online: %s", ani_net_last_iface());
      return StringValue(strdup("1"));
    }
    avk_printf("! %s", title);
    if (extra_desc[0]) avk_print_lines(extra_desc);
    avk_print_lines("! No internet connection detected in Android App Mode (BOOTMODE=1).");
    avk_print_lines("  Please enable Wi-Fi or Mobile Data and retry.");
    char * cargs[4] = { title, "Retry network check now?", "@alert", "Retry" };
    if (avk_confirm(4, cargs)) {
      if (ani_net_probe(0, NULL, 0)) {
        avk_printf("- Network online: %s", ani_net_last_iface());
        return StringValue(strdup("1"));
      }
    }
    return StringValue(strdup("0"));
  }

  aui_ensure_ready();
  byte in_android = (ag_backend() == 3) ? 1 : 0;
  ag_setbusy_withtext(in_android ? "Checking Android Network..." : "Checking Network / USB-C LAN...");
  if (ani_net_probe(in_android ? 0 : 1, NULL, 0)) {
    ani_audio_play("ok");
    return StringValue(strdup("1"));
  }

  while (1) {
    ani_audio_play("warn");
    char body[1024];
    if (in_android) {
      snprintf(body, sizeof(body),
               "%s%s"
               "<b>Status:</b> %s\n\n"
               "<#EF5350><b>No Internet Connection Detected!</b></#>\n\n"
               "Please enable <b>Wi-Fi</b> or <b>Mobile Data</b> and tap <b>Retry</b>, or tap <b>Abort</b>.",
               extra_desc[0] ? extra_desc : "",
               extra_desc[0] ? "\n\n" : "",
               ani_net_last_detail());
    }
    else {
      snprintf(body, sizeof(body),
               "%s%s"
               "<b>Status:</b> %s\n\n"
               "<#EF5350><b>No USB-C LAN / Internet in Recovery!</b></#>\n\n"
               "If your recovery kernel does not support USB-C Ethernet adapters, "
               "you <b>MUST</b> install this module in <b>Android App Mode (BOOTMODE=1)</b> "
               "via <b>Magisk, KernelSU, or APatch Manager</b> where Wi-Fi / Mobile Data is active.\n\n"
               "Plug in a USB-C LAN adapter and tap <b>Retry USB-C LAN</b>, or tap <b>Abort</b> to reboot into Android.",
               extra_desc[0] ? extra_desc : "",
               extra_desc[0] ? "\n\n" : "",
               ani_net_last_detail());
    }

    byte retry = aw_confirm(NULL, title, body, "@alert",
                            in_android ? "Retry" : "Retry USB-C LAN", "Abort");
    if (!retry) {
      return StringValue(strdup("0"));
    }
    ag_setbusy_withtext(in_android ? "Checking Android Network..." : "Probing USB-C LAN / DHCP...");
    if (ani_net_probe(in_android ? 0 : 1, NULL, 0)) {
      ani_audio_play("ok");
      return StringValue(strdup("1"));
    }
  }
}

/* Helper: copy file cleanly with 64 KB buffer + fsync */
static byte ani_handover_copy_file(const char * src, const char * dst) {
  int in_fd = open(src, O_RDONLY);
  if (in_fd < 0) return 0;
  int out_fd = open(dst, O_CREAT | O_WRONLY | O_TRUNC, 0644);
  if (out_fd < 0) {
    close(in_fd);
    return 0;
  }
  unsigned char buf[65536];
  byte ok = 1;
  while (1) {
    ssize_t r = read(in_fd, buf, sizeof(buf));
    if (r < 0) { ok = 0; break; }
    if (r == 0) break;
    ssize_t off = 0;
    while (off < r) {
      ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
      if (w <= 0) { ok = 0; break; }
      off += w;
    }
    if (!ok) break;
  }
  if (ok) fsync(out_fd);
  close(out_fd);
  close(in_fd);
  if (!ok) unlink(dst);
  return ok;
}

static void ani_handover_mkdir_p(const char * dir) {
  char tmp[256];
  snprintf(tmp, sizeof(tmp), "%s", dir);
  size_t len = strlen(tmp);
  size_t i;
  for (i = 1; i < len; i++) {
    if (tmp[i] == '/') {
      tmp[i] = '\0';
      mkdir(tmp, 0755);
      tmp[i] = '/';
    }
  }
  mkdir(tmp, 0755);
}

//*
//* handover_to_recovery([title [, desc [, auto_reboot]]])
//* Stages current wizard choices (.anipreset) + active ZIP + OpenRecoveryScript
//* from Booted Android (BOOTMODE=1) and reboots into Custom Recovery for automatic
//* unattended flashing. No-op returning "0" when already in Recovery (BOOTMODE=0).
//*
Value * AROMA_HANDOVER_TO_RECOVERY(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 3) {
    return ErrorAbort(state, "%s() expects 0..3 args ([title [, desc [, auto_reboot]]]), got %d", name, argc);
  }
  /* Already in Custom Recovery (BOOTMODE=0): no handover needed */
  if (ag_backend() != 3 && !ag_android_is_booted_env()) {
    return StringValue(strdup("0"));
  }

  char title[128] = "Reboot to Custom Recovery";
  char desc[512]  = "This operation requires Custom Recovery (TWRP / OrangeFox / AERA) to safely modify system partitions.";
  byte auto_reboot = 1;
  if (argc >= 1) {
    _INITARGS();
    if (args[0] && args[0][0]) snprintf(title, sizeof(title), "%s", args[0]);
    if (argc >= 2 && args[1] && args[1][0]) snprintf(desc, sizeof(desc), "%s", args[1]);
    if (argc >= 3 && args[2] && strcmp(args[2], "0") == 0) auto_reboot = 0;
    _FREEARGS();
  }

  char body[1024];
  snprintf(body, sizeof(body),
           "%s\n\n"
           "<b>Automatic Recovery Handover:</b>\n"
           "• All options you just selected will be saved.\n"
           "• Your phone will reboot into Custom Recovery and flash automatically via OpenRecoveryScript.\n"
           "• If your device uses a lockscreen PIN, unlock once in Recovery — flashing starts right after!\n\n"
           "<i>(Requires TWRP / OrangeFox / PitchBlack / AERA Recovery.)</i>",
           desc);

  byte confirmed = 0;
  if (a_volkey_mode()) {
    char * cargs[4] = { title, body, "@install", "Reboot & Flash" };
    confirmed = avk_confirm(4, cargs);
  }
  else {
    aui_ensure_ready();
    confirmed = aw_confirm(NULL, title, body, "@install", "Reboot & Flash", "Cancel");
  }
  if (!confirmed) {
    return StringValue(strdup("0"));
  }

  if (!a_volkey_mode()) {
    ag_setbusy_withtext("Staging Recovery Handover...");
  }

  /* 1. Pick surviving storage dir for ZIP + preset */
  const char * ani_dir = NULL;
  if (access("/sdcard", W_OK) == 0) {
    ani_handover_mkdir_p("/sdcard/ANI");
    ani_dir = "/sdcard/ANI";
  }
  else if (access("/data/media/0", W_OK) == 0) {
    ani_handover_mkdir_p("/data/media/0/ANI");
    ani_dir = "/data/media/0/ANI";
  }
  if (!ani_dir) {
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not access /sdcard/ANI to stage the flashable ZIP.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  char staged_zip[256];
  char staged_preset[256];
  snprintf(staged_zip,    sizeof(staged_zip),    "%s/.handover.zip",       ani_dir);
  snprintf(staged_preset, sizeof(staged_preset), "%s/.handover.anipreset", ani_dir);

  /* 2. Copy active ZIP to surviving storage */
  const char * src_zip = getArgv(1);
  if (!src_zip || !src_zip[0] || !ani_handover_copy_file(src_zip, staged_zip)) {
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not copy the active ZIP package to /sdcard/ANI/.handover.zip.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  /* 3. Save all current wizard choices into .handover.anipreset */
  if (ani_preset_save(staged_preset, NULL, 0) < 0) {
    unlink(staged_zip);
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not save your wizard selections to .handover.anipreset.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  /* 4. Write OpenRecoveryScript + mirror preset to /cache/recovery (or /data/cache/recovery) */
  const char * ors_dirs[] = { "/cache/recovery", "/data/cache/recovery", NULL };
  byte ors_ok = 0;
  int di;
  for (di = 0; ors_dirs[di] != NULL; di++) {
    ani_handover_mkdir_p(ors_dirs[di]);
    char ors_path[256], cp_preset[256];
    snprintf(ors_path,  sizeof(ors_path),  "%s/openrecoveryscript",   ors_dirs[di]);
    snprintf(cp_preset, sizeof(cp_preset), "%s/ani_handover.anipreset", ors_dirs[di]);
    (void) ani_handover_copy_file(staged_preset, cp_preset);

    FILE * fp = fopen(ors_path, "wb");
    if (fp) {
      fprintf(fp, "install /sdcard/ANI/.handover.zip\n");
      if (auto_reboot) {
        fprintf(fp, "reboot system\n");
      }
      fflush(fp);
      fsync(fileno(fp));
      fclose(fp);
      chmod(ors_path, 0644);
      ors_ok = 1;
      break;
    }
  }

  if (!ors_ok) {
    unlink(staged_zip);
    unlink(staged_preset);
    if (!a_volkey_mode()) {
      aw_alert(NULL, "Handover Failed", "Could not write /cache/recovery/openrecoveryscript.", "@alert", NULL);
    }
    return StringValue(strdup("0"));
  }

  sync();
  if (!a_volkey_mode()) {
    ani_audio_play("done");
  }
  a_reboot(1, "recovery");
  return StringValue(strdup("1"));
}

//*
//* filemanager
//*
Value * AROMA_FILEMANAGER(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc > 1) {
    return ErrorAbort(state, "%s() expects 0 or 1 args (optional start_path), got %d", name, argc);
  }
  if (a_volkey_mode()) {
    avk_print_lines("- AROMA-Next Filemanager requires Custom Recovery Touch GUI.");
    return StringValue(strdup("0"));
  }
  aui_ensure_ready();
  char * start_path = NULL;
  if (argc == 1) {
    _INITARGS();
    if (args[0] != NULL && args[0][0] != '\0') {
      start_path = strdup(args[0]);
    }
    _FREEARGS();
  }
  afm_run(NULL, start_path);
  if (start_path != NULL) {
    free(start_path);
  }
  aui_isbgredraw = 1;
  return StringValue(strdup("1"));
}

/************************************[ AROMA EDIFY REGISTER ]************************************/

//*
//* Register AROMA edify functions
//*
