/*
 * Host C Unit Test Suite for Modernized Edify Parser/Evaluator & aroma_mem.h
 *
 * Build & Run:
 *   gcc -std=c11 -Wall -Wextra -Werror -D_AROMA_NODEBUG \
 *       tests/test_edify.c src/edify/expr.c src/edify/parser.c src/libs/aroma_memory.c \
 *       -o test_edify && ./test_edify
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/edify/expr.h"
#include "../src/aroma_mem.h"

static Value * stub_fn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name; (void) state; (void) argc; (void) argv;
  char * s = (char *) malloc(1);
  s[0] = '\0';
  return StringValue(s);
}

static void register_all_aroma_stubs(void) {
  static const char * const names[] = {
    "setcolor", "ini_set", "ini_get", "calibrate", "calibrate_matrix", "calibtool",
    "theme", "accent", "is_volkey", "fontload", "fontresload", "loadlang", "lang",
    "getvar", "setvar", "appendvar", "prependvar", "file_getprop", "prop", "zipprop",
    "resprop", "sysprop", "property_get", "writetmpfile", "write", "readtmpfile", "read",
    "ziptotmp", "restotmp", "readfile", "readfile_aroma", "zipread", "resread",
    "zipexec", "resexec", "run_program", "exec", "anisplash", "splash", "checkbox",
    "form", "selectbox", "textbox", "viewbox", "checkviewbox", "agreebox", "menubox",
    "slider", "inputbox", "summary", "preset_save", "preset_load", "sound",
    "net_status", "require_network", "handover_to_recovery", "live_appearance", "install",
    "filemanager", "alert", "textdialog", "confirm", "getdisksize", "getdiskfree",
    "getdiskusedpercent", "cmp", "cal", "iif", "exit", "pleasewait", "reboot", "back",
    "goto", "gotolabel", "include", "eval", "wizard", NULL
  };
  RegisterBuiltins();
  for (int i = 0; names[i] != NULL; ++i) {
    RegisterFunction(names[i], stub_fn);
  }
  FinishRegistration();
}

static char * eval_script(const char * script, int expect_parse_ok) {
  Expr * root = NULL;
  int errs = 0;
  yy_scan_string(script);
  int rc = yyparse(&root, &errs);
  if (!expect_parse_ok) {
    assert(rc != 0 || errs > 0);
    assert(root == NULL);
    return NULL;
  }
  assert(rc == 0 && errs == 0 && root != NULL);

  State st;
  st.cookie = NULL;
  st.script = (char *) script;
  st.errmsg = NULL;

  char * out = Evaluate(&st, root);
  FreeExpr(root);
  if (st.errmsg) free(st.errmsg);
  return out;
}

static void test_aroma_mem(void) {
  char * p = (char *) malloc(64);
  assert(p != NULL);
  strcpy(p, "aroma-next");
  p = (char *) realloc(p, 128);
  assert(p != NULL && strcmp(p, "aroma-next") == 0);
  free(p);
  assert(p == NULL); /* NULL-clearing guarantee */

  /* Double-free must be a safe no-op */
  free(p);
  assert(p == NULL);

  int * arr = (int *) calloc(16, sizeof(int));
  assert(arr != NULL);
  for (int i = 0; i < 16; ++i) assert(arr[i] == 0);
  free(arr);
  assert(arr == NULL);

  printf("[PASS] test_aroma_mem\n");
}

static void test_edify_expressions(void) {
  char * r;

  r = eval_script("\"hello\" + \" \" + \"world\";", 1);
  assert(r != NULL && strcmp(r, "hello world") == 0);
  free(r);

  r = eval_script("if (\"a\" == \"a\" && \"b\" != \"c\") then \"yes\" else \"no\" endif;", 1);
  assert(r != NULL && strcmp(r, "yes") == 0);
  free(r);

  r = eval_script("if !(\"\" || \"\") then concat(\"A\", \"\\x42\", \"\\n\", \"C\") endif # eof comment", 1);
  assert(r != NULL && strcmp(r, "AB\nC") == 0);
  free(r);

  r = eval_script("less_than_int(10, 20) && greater_than_int(30, 20) && is_substring(\"Next\", \"AROMA-Next\")", 1);
  assert(r != NULL && strcmp(r, "t") == 0);
  free(r);

  /* Trailing comma tolerance in arglists (e.g. anisplash) */
  r = eval_script("concat(\"x\", \"y\", );", 1);
  assert(r != NULL && strcmp(r, "xy") == 0);
  free(r);

  /* > 4 KB quoted string literal (old Flex lexer overflowed at 1024 bytes!) */
  size_t big_n = 4096;
  char * big_script = (char *) malloc(big_n + 16);
  big_script[0] = '"';
  memset(big_script + 1, 'Z', big_n);
  big_script[1 + big_n] = '"';
  big_script[2 + big_n] = ';';
  big_script[3 + big_n] = '\0';

  r = eval_script(big_script, 1);
  assert(r != NULL && strlen(r) == big_n);
  free(r);
  free(big_script);

  /* Error reporting */
  eval_script("ini_set(\"a\", \"b\");\nunknown_func_xyz(1, 2);", 0);
  assert(yyErrLine() == 2);
  assert(strstr(yyErrMsg(), "unknown function") != NULL);

  eval_script("\"unterminated", 0);
  assert(yyErrLine() == 1);

  printf("[PASS] test_edify_expressions\n");
}

static void test_parse_real_configs(void) {
  static const char * const files[] = {
    "assets/META-INF/com/google/android/aroma-config",
    "demo-template/META-INF/com/google/android/aroma-config",
    "magisk-template/META-INF/com/google/android/aroma-config",
    "filemanager-template/META-INF/com/google/android/aroma-config",
    NULL
  };

  for (int i = 0; files[i] != NULL; ++i) {
    FILE * fp = fopen(files[i], "rb");
    assert(fp != NULL);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char * buf = (char *) malloc((size_t) sz + 1);
    size_t n = fread(buf, 1, (size_t) sz, fp);
    buf[n] = '\0';
    fclose(fp);

    /* Strip UTF-8 BOM if present */
    const char * src = buf;
    if (n >= 3 && (unsigned char) src[0] == 0xEF &&
        (unsigned char) src[1] == 0xBB && (unsigned char) src[2] == 0xBF) {
      src += 3;
    }

    Expr * root = NULL;
    int errs = 0;
    yy_scan_string(src);
    int rc = yyparse(&root, &errs);
    if (rc != 0 || errs > 0) {
      fprintf(stderr, "Failed parsing %s at %d:%d (%s)\n", files[i], yyErrLine(), yyErrCol(), yyErrMsg());
    }
    assert(rc == 0 && errs == 0 && root != NULL);
    FreeExpr(root);
    free(buf);
    printf("[PASS] parsed real config: %s\n", files[i]);
  }
}

int main(void) {
  register_all_aroma_stubs();
  test_aroma_mem();
  test_edify_expressions();
  test_parse_real_configs();
  printf("ALL EDIFY & MEMORY UNIT TESTS PASSED!\n");
  return 0;
}
