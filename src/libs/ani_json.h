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
 * Zero-dependency embedded JSON / JSONC DOM parser for AROMA-Next-Installer.
 * Supports RFC 8259 JSON plus // line comments, block comments, and trailing commas.
 */

#ifndef __ANI_JSON_H__
#define __ANI_JSON_H__

#include <stddef.h>
#include <stdint.h>

typedef enum {
  ANI_JSON_NULL = 0,
  ANI_JSON_BOOL,
  ANI_JSON_NUMBER,
  ANI_JSON_STRING,
  ANI_JSON_ARRAY,
  ANI_JSON_OBJECT
} ani_json_type_t;

typedef struct ani_json_val ani_json_val_t;

typedef struct {
  char * key;
  ani_json_val_t * val;
} ani_json_kv_t;

struct ani_json_val {
  ani_json_type_t type;
  union {
    int boolean;
    struct {
      double dval;
      int64_t ival;
      int is_int;
    } num;
    struct {
      char * ptr;
      size_t len;
    } str;
    struct {
      ani_json_val_t ** items;
      size_t count;
      size_t cap;
    } arr;
    struct {
      ani_json_kv_t * pairs;
      size_t count;
      size_t cap;
    } obj;
  } u;
};

typedef struct {
  int line;
  int col;
  char msg[128];
} ani_json_err_t;

ani_json_val_t * ani_json_parse(const char * src, size_t len, ani_json_err_t * err);
void             ani_json_free(ani_json_val_t * val);

const ani_json_val_t * ani_json_obj_get(const ani_json_val_t * obj, const char * key);
size_t                 ani_json_obj_len(const ani_json_val_t * obj);
const char *           ani_json_obj_key(const ani_json_val_t * obj, size_t idx);
const ani_json_val_t * ani_json_obj_val(const ani_json_val_t * obj, size_t idx);

size_t                 ani_json_arr_len(const ani_json_val_t * arr);
const ani_json_val_t * ani_json_arr_get(const ani_json_val_t * arr, size_t idx);

const char * ani_json_str(const ani_json_val_t * val, const char * fallback);
int64_t      ani_json_int(const ani_json_val_t * val, int64_t fallback);
int          ani_json_bool(const ani_json_val_t * val, int fallback);
void         ani_json_to_str(const ani_json_val_t * val, char * out, size_t out_sz);

#endif /* __ANI_JSON_H__ */
