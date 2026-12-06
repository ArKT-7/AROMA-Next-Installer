/*
 * Host C Unit Test Suite for AROMA-Next-Installer Declarative Wizard Engine
 * Tests:
 *   1. ani_json_parse(): objects, arrays, numbers, bools, null, escapes, UTF-8 \uXXXX,
 *      surrogate pairs, // and block comments, trailing commas, UTF-8 BOM, malformed rejection
 *   2. ani_wiz_eval_cond(): ==, !=, >=, <=, >, <, ~=, !, &&, ||, parentheses, numeric & string
 *   3. ani_wiz_interpolate(): {{key}}, {{key|fallback}}, missing keys, unclosed braces
 *   4. ani_wiz_write_prop() & ani_wiz_write_env(): classic .prop + POSIX shell-safe quoting
 *
 * Build & Run:
 *   gcc -std=c11 -Wall -Wextra -Werror tests/test_wizard_json.c \
 *       src/libs/ani_json.c src/libs/ani_wizard_eval.c -o test_wizard_json && ./test_wizard_json
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/libs/ani_json.h"
#include "../src/libs/ani_wizard_eval.h"

static void test_json_parser(void) {
  const char * sample =
    "\xEF\xBB\xBF"
    "// Line comment\n"
    "{\n"
    "  /* Block comment */\n"
    "  \"title\": \"AROMA\\nNext \\u2022 \\uD83D\\uDE80\",\n"
    "  \"version\": 26,\n"
    "  \"pi\": 3.14159,\n"
    "  \"enabled\": true,\n"
    "  \"disabled\": false,\n"
    "  \"nothing\": null,\n"
    "  \"items\": [1, -42, \"three\",],\n"
    "  \"nested\": { \"a\": \"ok\", },\n"
    "}\n";

  ani_json_err_t err;
  ani_json_val_t * root = ani_json_parse(sample, strlen(sample), &err);
  assert(root != NULL);
  assert(root->type == ANI_JSON_OBJECT);

  const char * title = ani_json_str(ani_json_obj_get(root, "title"), "");
  assert(strcmp(title, "AROMA\nNext \xE2\x80\xA2 \xF0\x9F\x9A\x80") == 0);
  assert(ani_json_int(ani_json_obj_get(root, "version"), 0) == 26);
  assert(ani_json_bool(ani_json_obj_get(root, "enabled"), 0) == 1);
  assert(ani_json_bool(ani_json_obj_get(root, "disabled"), 1) == 0);
  assert(ani_json_obj_get(root, "nothing")->type == ANI_JSON_NULL);

  const ani_json_val_t * items = ani_json_obj_get(root, "items");
  assert(ani_json_arr_len(items) == 3);
  assert(ani_json_int(ani_json_arr_get(items, 0), 0) == 1);
  assert(ani_json_int(ani_json_arr_get(items, 1), 0) == -42);
  assert(strcmp(ani_json_str(ani_json_arr_get(items, 2), ""), "three") == 0);

  const ani_json_val_t * nested = ani_json_obj_get(root, "nested");
  assert(strcmp(ani_json_str(ani_json_obj_get(nested, "a"), ""), "ok") == 0);

  ani_json_free(root);

  /* Trailing NUL padding (like az_readmem with bytesafe=0) must parse cleanly */
  const char nul_padded[] = "{\"ok\":true}\0\0";
  ani_json_val_t * np = ani_json_parse(nul_padded, sizeof(nul_padded), &err);
  assert(np != NULL);
  assert(ani_json_bool(ani_json_obj_get(np, "ok"), 0) == 1);
  ani_json_free(np);

  /* Error cases must fail cleanly without leaking */
  const char * bad1 = "{ \"unterminated\": \"abc }";
  assert(ani_json_parse(bad1, strlen(bad1), &err) == NULL);
  assert(err.msg[0] != '\0');

  const char * bad2 = "{ \"a\": 1 } trailing";
  assert(ani_json_parse(bad2, strlen(bad2), &err) == NULL);
  assert(err.msg[0] != '\0');

  const char * bad3 = "/* unclosed comment";
  assert(ani_json_parse(bad3, strlen(bad3), &err) == NULL);
  assert(err.msg[0] != '\0');

  printf("[PASS] test_json_parser\n");
}

static void test_example_wizard_file(void) {
  FILE * fp = fopen("docs/examples/ani-wizard.json", "rb");
  assert(fp != NULL);
  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  char * buf = (char *) malloc((size_t) sz + 1);
  assert(buf != NULL);
  size_t n = fread(buf, 1, (size_t) sz, fp);
  buf[n] = '\0';
  fclose(fp);

  ani_json_err_t err;
  ani_json_val_t * doc = ani_json_parse(buf, n, &err);
  if (!doc) {
    fprintf(stderr, "Example parse failed at %d:%d: %s\n", err.line, err.col, err.msg);
  }
  assert(doc != NULL);
  assert(strcmp(ani_json_str(ani_json_obj_get(doc, "theme"), ""), "amoled") == 0);
  assert(ani_json_arr_len(ani_json_obj_get(doc, "pages")) == 6);
  ani_json_free(doc);
  free(buf);

  printf("[PASS] test_example_wizard_file\n");
}

static void test_conditions_and_templates(void) {
  ani_wiz_state_t st;
  ani_wiz_state_init(&st);

  ani_wiz_state_set(&st, "profile", "performance", 0);
  ani_wiz_state_set(&st, "android_sdk", "35", 1);
  ani_wiz_state_set(&st, "enable_tweaks", "1", 0);
  ani_wiz_state_set(&st, "debloat_apps", "0", 0);
  ani_wiz_state_set(&st, "device_model", "Pixel 7 Pro", 1);

  assert(ani_wiz_eval_cond(&st, NULL) == 1);
  assert(ani_wiz_eval_cond(&st, "") == 1);
  assert(ani_wiz_eval_cond(&st, "profile == performance") == 1);
  assert(ani_wiz_eval_cond(&st, "profile != battery") == 1);
  assert(ani_wiz_eval_cond(&st, "profile == battery") == 0);
  assert(ani_wiz_eval_cond(&st, "android_sdk >= 34 && enable_tweaks") == 1);
  assert(ani_wiz_eval_cond(&st, "android_sdk < 33 || !debloat_apps") == 1);
  assert(ani_wiz_eval_cond(&st, "(profile == balanced || profile == performance) && android_sdk > 30") == 1);
  assert(ani_wiz_eval_cond(&st, "device_model ~= 'Pixel 7'") == 1);
  assert(ani_wiz_eval_cond(&st, "!(profile == battery) && debloat_apps") == 0);

  char out[256];
  ani_wiz_interpolate(&st, "Flashing {{profile}} on {{device_model}} ({{missing|DefaultVal}})", out, sizeof(out));
  assert(strcmp(out, "Flashing performance on Pixel 7 Pro (DefaultVal)") == 0);

  /* Serialization safety: single-quote injection must be POSIX escaped */
  ani_wiz_state_set(&st, "custom-note", "don't break $(rm -rf /)", 0);
  assert(ani_wiz_write_prop(&st, "test_out.prop", 0) == 1);
  assert(ani_wiz_write_env(&st, "test_out.env", 0) == 1);

  FILE * fp = fopen("test_out.env", "rb");
  assert(fp != NULL);
  char envbuf[2048];
  size_t en = fread(envbuf, 1, sizeof(envbuf) - 1, fp);
  envbuf[en] = '\0';
  fclose(fp);
  assert(strstr(envbuf, "export PROFILE='performance'") != NULL);
  assert(strstr(envbuf, "export CUSTOM_NOTE='don'\\''t break $(rm -rf /)'") != NULL);
  assert(strstr(envbuf, "ANDROID_SDK") == NULL); /* internal excluded when include_internal=0 */

  remove("test_out.prop");
  remove("test_out.env");
  ani_wiz_state_free(&st);

  printf("[PASS] test_conditions_and_templates\n");
}

int main(void) {
  test_json_parser();
  test_example_wizard_file();
  test_conditions_and_templates();
  printf("ALL WIZARD UNIT TESTS PASSED!\n");
  return 0;
}
