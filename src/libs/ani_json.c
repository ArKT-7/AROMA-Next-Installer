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

#include "ani_json.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ANI_JSON_MAX_DEPTH 64

typedef struct {
  const char * src;
  size_t len;
  size_t pos;
  int line;
  int col;
  int depth;
  ani_json_err_t * err;
} ani_jp_t;

static void jp_set_err(ani_jp_t * p, const char * msg) {
  if (!p->err || p->err->msg[0] != '\0') return;
  p->err->line = p->line;
  p->err->col  = p->col;
  snprintf(p->err->msg, sizeof(p->err->msg), "%s", msg ? msg : "parse error");
}

static char jp_peek(const ani_jp_t * p) {
  return (p->pos < p->len) ? p->src[p->pos] : '\0';
}

static char jp_next(ani_jp_t * p) {
  if (p->pos >= p->len) return '\0';
  char c = p->src[p->pos++];
  if (c == '\n') {
    p->line++;
    p->col = 1;
  } else {
    p->col++;
  }
  return c;
}

static int jp_skip_ws(ani_jp_t * p) {
  while (p->pos < p->len) {
    char c = p->src[p->pos];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      jp_next(p);
      continue;
    }
    if (c == '/' && p->pos + 1 < p->len) {
      char n = p->src[p->pos + 1];
      if (n == '/') {
        jp_next(p);
        jp_next(p);
        while (p->pos < p->len && p->src[p->pos] != '\n') {
          jp_next(p);
        }
        continue;
      }
      if (n == '*') {
        jp_next(p);
        jp_next(p);
        int closed = 0;
        while (p->pos + 1 < p->len) {
          if (p->src[p->pos] == '*' && p->src[p->pos + 1] == '/') {
            jp_next(p);
            jp_next(p);
            closed = 1;
            break;
          }
          jp_next(p);
        }
        if (!closed) {
          jp_set_err(p, "unterminated block comment");
          return 0;
        }
        continue;
      }
    }
    break;
  }
  return 1;
}

static ani_json_val_t * jp_alloc(ani_json_type_t type) {
  ani_json_val_t * v = (ani_json_val_t *) calloc(1, sizeof(ani_json_val_t));
  if (v) v->type = type;
  return v;
}

static int jp_hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

static int jp_parse_hex4(ani_jp_t * p, uint32_t * out) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) {
    int d = jp_hex_digit(jp_next(p));
    if (d < 0) {
      jp_set_err(p, "invalid \\uXXXX escape");
      return 0;
    }
    v = (v << 4) | (uint32_t) d;
  }
  *out = v;
  return 1;
}

static int jp_buf_push(char ** buf, size_t * len, size_t * cap, char c) {
  if (*len + 2 > *cap) {
    size_t ncap = (*cap == 0) ? 64 : (*cap * 2);
    char * nb = (char *) realloc(*buf, ncap);
    if (!nb) return 0;
    *buf = nb;
    *cap = ncap;
  }
  (*buf)[(*len)++] = c;
  (*buf)[*len] = '\0';
  return 1;
}

static int jp_buf_push_utf8(char ** buf, size_t * len, size_t * cap, uint32_t cp) {
  if (cp <= 0x7F) {
    return jp_buf_push(buf, len, cap, (char) cp);
  }
  if (cp <= 0x7FF) {
    return jp_buf_push(buf, len, cap, (char) (0xC0 | (cp >> 6))) &&
           jp_buf_push(buf, len, cap, (char) (0x80 | (cp & 0x3F)));
  }
  if (cp <= 0xFFFF) {
    return jp_buf_push(buf, len, cap, (char) (0xE0 | (cp >> 12))) &&
           jp_buf_push(buf, len, cap, (char) (0x80 | ((cp >> 6) & 0x3F))) &&
           jp_buf_push(buf, len, cap, (char) (0x80 | (cp & 0x3F)));
  }
  if (cp <= 0x10FFFF) {
    return jp_buf_push(buf, len, cap, (char) (0xF0 | (cp >> 18))) &&
           jp_buf_push(buf, len, cap, (char) (0x80 | ((cp >> 12) & 0x3F))) &&
           jp_buf_push(buf, len, cap, (char) (0x80 | ((cp >> 6) & 0x3F))) &&
           jp_buf_push(buf, len, cap, (char) (0x80 | (cp & 0x3F)));
  }
  return 0;
}

static char * jp_parse_raw_string(ani_jp_t * p, size_t * out_len) {
  if (jp_next(p) != '"') {
    jp_set_err(p, "expected '\"'");
    return NULL;
  }
  char * buf = (char *) malloc(32);
  if (!buf) {
    jp_set_err(p, "out of memory");
    return NULL;
  }
  buf[0] = '\0';
  size_t len = 0;
  size_t cap = 32;

  while (p->pos < p->len) {
    char c = jp_next(p);
    if (c == '"') {
      if (out_len) *out_len = len;
      return buf;
    }
    if ((unsigned char) c < 0x20) {
      free(buf);
      jp_set_err(p, "unescaped control character in string");
      return NULL;
    }
    if (c == '\\') {
      char e = jp_next(p);
      switch (e) {
        case '"':  if (!jp_buf_push(&buf, &len, &cap, '"'))  goto oom; break;
        case '\\': if (!jp_buf_push(&buf, &len, &cap, '\\')) goto oom; break;
        case '/':  if (!jp_buf_push(&buf, &len, &cap, '/'))  goto oom; break;
        case 'b':  if (!jp_buf_push(&buf, &len, &cap, '\b')) goto oom; break;
        case 'f':  if (!jp_buf_push(&buf, &len, &cap, '\f')) goto oom; break;
        case 'n':  if (!jp_buf_push(&buf, &len, &cap, '\n')) goto oom; break;
        case 'r':  if (!jp_buf_push(&buf, &len, &cap, '\r')) goto oom; break;
        case 't':  if (!jp_buf_push(&buf, &len, &cap, '\t')) goto oom; break;
        case 'u': {
          uint32_t cp = 0;
          if (!jp_parse_hex4(p, &cp)) { free(buf); return NULL; }
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (p->pos + 2 <= p->len && p->src[p->pos] == '\\' && p->src[p->pos + 1] == 'u') {
              jp_next(p);
              jp_next(p);
              uint32_t low = 0;
              if (!jp_parse_hex4(p, &low)) { free(buf); return NULL; }
              if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
              }
            }
          }
          if (!jp_buf_push_utf8(&buf, &len, &cap, cp)) goto oom;
        } break;
        default:
          free(buf);
          jp_set_err(p, "invalid escape sequence");
          return NULL;
      }
    } else {
      if (!jp_buf_push(&buf, &len, &cap, c)) goto oom;
    }
  }

  free(buf);
  jp_set_err(p, "unterminated string");
  return NULL;

oom:
  free(buf);
  jp_set_err(p, "out of memory");
  return NULL;
}

static ani_json_val_t * jp_parse_value(ani_jp_t * p);

static ani_json_val_t * jp_parse_array(ani_jp_t * p) {
  jp_next(p); /* '[' */
  ani_json_val_t * v = jp_alloc(ANI_JSON_ARRAY);
  if (!v) { jp_set_err(p, "out of memory"); return NULL; }

  if (!jp_skip_ws(p)) { ani_json_free(v); return NULL; }
  if (jp_peek(p) == ']') {
    jp_next(p);
    return v;
  }

  for (;;) {
    if (!jp_skip_ws(p)) { ani_json_free(v); return NULL; }
    if (jp_peek(p) == ']') {
      jp_next(p); /* allow trailing comma */
      return v;
    }
    ani_json_val_t * item = jp_parse_value(p);
    if (!item) { ani_json_free(v); return NULL; }

    if (v->u.arr.count == v->u.arr.cap) {
      size_t ncap = (v->u.arr.cap == 0) ? 8 : (v->u.arr.cap * 2);
      ani_json_val_t ** ni = (ani_json_val_t **) realloc(v->u.arr.items, ncap * sizeof(ani_json_val_t *));
      if (!ni) { ani_json_free(item); ani_json_free(v); jp_set_err(p, "out of memory"); return NULL; }
      v->u.arr.items = ni;
      v->u.arr.cap   = ncap;
    }
    v->u.arr.items[v->u.arr.count++] = item;

    if (!jp_skip_ws(p)) { ani_json_free(v); return NULL; }
    char c = jp_peek(p);
    if (c == ',') {
      jp_next(p);
      continue;
    }
    if (c == ']') {
      jp_next(p);
      return v;
    }
    ani_json_free(v);
    jp_set_err(p, "expected ',' or ']' in array");
    return NULL;
  }
}

static ani_json_val_t * jp_parse_object(ani_jp_t * p) {
  jp_next(p); /* '{' */
  ani_json_val_t * v = jp_alloc(ANI_JSON_OBJECT);
  if (!v) { jp_set_err(p, "out of memory"); return NULL; }

  if (!jp_skip_ws(p)) { ani_json_free(v); return NULL; }
  if (jp_peek(p) == '}') {
    jp_next(p);
    return v;
  }

  for (;;) {
    if (!jp_skip_ws(p)) { ani_json_free(v); return NULL; }
    if (jp_peek(p) == '}') {
      jp_next(p); /* allow trailing comma */
      return v;
    }
    if (jp_peek(p) != '"') {
      ani_json_free(v);
      jp_set_err(p, "expected string key in object");
      return NULL;
    }
    char * key = jp_parse_raw_string(p, NULL);
    if (!key) { ani_json_free(v); return NULL; }

    if (!jp_skip_ws(p) || jp_next(p) != ':') {
      free(key);
      ani_json_free(v);
      jp_set_err(p, "expected ':' after object key");
      return NULL;
    }
    if (!jp_skip_ws(p)) { free(key); ani_json_free(v); return NULL; }

    ani_json_val_t * val = jp_parse_value(p);
    if (!val) { free(key); ani_json_free(v); return NULL; }

    /* Replace duplicate key in-place if already present */
    int replaced = 0;
    for (size_t i = 0; i < v->u.obj.count; i++) {
      if (strcmp(v->u.obj.pairs[i].key, key) == 0) {
        free(key);
        ani_json_free(v->u.obj.pairs[i].val);
        v->u.obj.pairs[i].val = val;
        replaced = 1;
        break;
      }
    }
    if (!replaced) {
      if (v->u.obj.count == v->u.obj.cap) {
        size_t ncap = (v->u.obj.cap == 0) ? 8 : (v->u.obj.cap * 2);
        ani_json_kv_t * np = (ani_json_kv_t *) realloc(v->u.obj.pairs, ncap * sizeof(ani_json_kv_t));
        if (!np) { free(key); ani_json_free(val); ani_json_free(v); jp_set_err(p, "out of memory"); return NULL; }
        v->u.obj.pairs = np;
        v->u.obj.cap   = ncap;
      }
      v->u.obj.pairs[v->u.obj.count].key = key;
      v->u.obj.pairs[v->u.obj.count].val = val;
      v->u.obj.count++;
    }

    if (!jp_skip_ws(p)) { ani_json_free(v); return NULL; }
    char c = jp_peek(p);
    if (c == ',') {
      jp_next(p);
      continue;
    }
    if (c == '}') {
      jp_next(p);
      return v;
    }
    ani_json_free(v);
    jp_set_err(p, "expected ',' or '}' in object");
    return NULL;
  }
}

static ani_json_val_t * jp_parse_number(ani_jp_t * p) {
  size_t start = p->pos;
  int is_float = 0;

  if (jp_peek(p) == '-') jp_next(p);
  if (jp_peek(p) == '0') {
    jp_next(p);
  } else if (isdigit((unsigned char) jp_peek(p))) {
    while (isdigit((unsigned char) jp_peek(p))) jp_next(p);
  } else {
    jp_set_err(p, "invalid number");
    return NULL;
  }

  if (jp_peek(p) == '.') {
    is_float = 1;
    jp_next(p);
    if (!isdigit((unsigned char) jp_peek(p))) {
      jp_set_err(p, "invalid fractional number");
      return NULL;
    }
    while (isdigit((unsigned char) jp_peek(p))) jp_next(p);
  }

  if (jp_peek(p) == 'e' || jp_peek(p) == 'E') {
    is_float = 1;
    jp_next(p);
    if (jp_peek(p) == '+' || jp_peek(p) == '-') jp_next(p);
    if (!isdigit((unsigned char) jp_peek(p))) {
      jp_set_err(p, "invalid exponent");
      return NULL;
    }
    while (isdigit((unsigned char) jp_peek(p))) jp_next(p);
  }

  size_t nlen = p->pos - start;
  if (nlen >= 64) {
    jp_set_err(p, "number too long");
    return NULL;
  }
  char tmp[64];
  memcpy(tmp, p->src + start, nlen);
  tmp[nlen] = '\0';

  ani_json_val_t * v = jp_alloc(ANI_JSON_NUMBER);
  if (!v) { jp_set_err(p, "out of memory"); return NULL; }

  errno = 0;
  char * endp = NULL;
  if (!is_float) {
    long long iv = strtoll(tmp, &endp, 10);
    if (errno == 0 && endp && *endp == '\0') {
      v->u.num.ival   = (int64_t) iv;
      v->u.num.dval   = (double) iv;
      v->u.num.is_int = 1;
      return v;
    }
  }
  v->u.num.dval   = strtod(tmp, &endp);
  v->u.num.ival   = (int64_t) v->u.num.dval;
  v->u.num.is_int = 0;
  return v;
}

static int jp_match_lit(ani_jp_t * p, const char * lit) {
  size_t n = strlen(lit);
  if (p->pos + n > p->len) return 0;
  if (memcmp(p->src + p->pos, lit, n) != 0) return 0;
  for (size_t i = 0; i < n; i++) jp_next(p);
  return 1;
}

static ani_json_val_t * jp_parse_value(ani_jp_t * p) {
  if (!jp_skip_ws(p)) return NULL;
  if (p->depth >= ANI_JSON_MAX_DEPTH) {
    jp_set_err(p, "maximum nesting depth exceeded");
    return NULL;
  }

  char c = jp_peek(p);
  if (c == '\0') {
    jp_set_err(p, "unexpected end of input");
    return NULL;
  }

  if (c == '{') {
    p->depth++;
    ani_json_val_t * v = jp_parse_object(p);
    p->depth--;
    return v;
  }
  if (c == '[') {
    p->depth++;
    ani_json_val_t * v = jp_parse_array(p);
    p->depth--;
    return v;
  }
  if (c == '"') {
    size_t slen = 0;
    char * s = jp_parse_raw_string(p, &slen);
    if (!s) return NULL;
    ani_json_val_t * v = jp_alloc(ANI_JSON_STRING);
    if (!v) { free(s); jp_set_err(p, "out of memory"); return NULL; }
    v->u.str.ptr = s;
    v->u.str.len = slen;
    return v;
  }
  if (c == '-' || isdigit((unsigned char) c)) {
    return jp_parse_number(p);
  }
  if (c == 't' && jp_match_lit(p, "true")) {
    ani_json_val_t * v = jp_alloc(ANI_JSON_BOOL);
    if (!v) { jp_set_err(p, "out of memory"); return NULL; }
    v->u.boolean = 1;
    return v;
  }
  if (c == 'f' && jp_match_lit(p, "false")) {
    ani_json_val_t * v = jp_alloc(ANI_JSON_BOOL);
    if (!v) { jp_set_err(p, "out of memory"); return NULL; }
    v->u.boolean = 0;
    return v;
  }
  if (c == 'n' && jp_match_lit(p, "null")) {
    return jp_alloc(ANI_JSON_NULL);
  }

  jp_set_err(p, "unexpected token");
  return NULL;
}

ani_json_val_t * ani_json_parse(const char * src, size_t len, ani_json_err_t * err) {
  if (err) {
    err->line = 1;
    err->col  = 1;
    err->msg[0] = '\0';
  }
  if (!src) {
    if (err) snprintf(err->msg, sizeof(err->msg), "null input");
    return NULL;
  }
  /* Trim trailing NUL padding (e.g. az_readmem(..., bytesafe=0) includes NUL in sz) */
  while (len > 0 && src[len - 1] == '\0') {
    len--;
  }
  /* Strip optional UTF-8 BOM */
  if (len >= 3 && (unsigned char) src[0] == 0xEF &&
      (unsigned char) src[1] == 0xBB && (unsigned char) src[2] == 0xBF) {
    src += 3;
    len -= 3;
  }

  ani_jp_t p;
  p.src   = src;
  p.len   = len;
  p.pos   = 0;
  p.line  = 1;
  p.col   = 1;
  p.depth = 0;
  p.err   = err;

  ani_json_val_t * root = jp_parse_value(&p);
  if (!root) return NULL;
  if (!jp_skip_ws(&p)) {
    ani_json_free(root);
    return NULL;
  }
  if (p.pos < p.len) {
    jp_set_err(&p, "trailing characters after JSON document");
    ani_json_free(root);
    return NULL;
  }
  return root;
}

void ani_json_free(ani_json_val_t * val) {
  if (!val) return;
  switch (val->type) {
    case ANI_JSON_STRING:
      free(val->u.str.ptr);
      break;
    case ANI_JSON_ARRAY:
      for (size_t i = 0; i < val->u.arr.count; i++) {
        ani_json_free(val->u.arr.items[i]);
      }
      free(val->u.arr.items);
      break;
    case ANI_JSON_OBJECT:
      for (size_t i = 0; i < val->u.obj.count; i++) {
        free(val->u.obj.pairs[i].key);
        ani_json_free(val->u.obj.pairs[i].val);
      }
      free(val->u.obj.pairs);
      break;
    default:
      break;
  }
  free(val);
}

const ani_json_val_t * ani_json_obj_get(const ani_json_val_t * obj, const char * key) {
  if (!obj || obj->type != ANI_JSON_OBJECT || !key) return NULL;
  for (size_t i = 0; i < obj->u.obj.count; i++) {
    if (strcmp(obj->u.obj.pairs[i].key, key) == 0) {
      return obj->u.obj.pairs[i].val;
    }
  }
  return NULL;
}

size_t ani_json_obj_len(const ani_json_val_t * obj) {
  if (!obj || obj->type != ANI_JSON_OBJECT) return 0;
  return obj->u.obj.count;
}

const char * ani_json_obj_key(const ani_json_val_t * obj, size_t idx) {
  if (!obj || obj->type != ANI_JSON_OBJECT || idx >= obj->u.obj.count) return NULL;
  return obj->u.obj.pairs[idx].key;
}

const ani_json_val_t * ani_json_obj_val(const ani_json_val_t * obj, size_t idx) {
  if (!obj || obj->type != ANI_JSON_OBJECT || idx >= obj->u.obj.count) return NULL;
  return obj->u.obj.pairs[idx].val;
}

size_t ani_json_arr_len(const ani_json_val_t * arr) {
  if (!arr || arr->type != ANI_JSON_ARRAY) return 0;
  return arr->u.arr.count;
}

const ani_json_val_t * ani_json_arr_get(const ani_json_val_t * arr, size_t idx) {
  if (!arr || arr->type != ANI_JSON_ARRAY || idx >= arr->u.arr.count) return NULL;
  return arr->u.arr.items[idx];
}

const char * ani_json_str(const ani_json_val_t * val, const char * fallback) {
  if (!val || val->type != ANI_JSON_STRING || !val->u.str.ptr) return fallback;
  return val->u.str.ptr;
}

int64_t ani_json_int(const ani_json_val_t * val, int64_t fallback) {
  if (!val) return fallback;
  if (val->type == ANI_JSON_NUMBER) return val->u.num.ival;
  if (val->type == ANI_JSON_BOOL)   return val->u.boolean ? 1 : 0;
  if (val->type == ANI_JSON_STRING && val->u.str.ptr && val->u.str.ptr[0]) {
    char * endp = NULL;
    long long v = strtoll(val->u.str.ptr, &endp, 10);
    if (endp && *endp == '\0') return (int64_t) v;
  }
  return fallback;
}

int ani_json_bool(const ani_json_val_t * val, int fallback) {
  if (!val) return fallback;
  if (val->type == ANI_JSON_BOOL)   return val->u.boolean ? 1 : 0;
  if (val->type == ANI_JSON_NUMBER) return (val->u.num.ival != 0 || val->u.num.dval != 0.0) ? 1 : 0;
  if (val->type == ANI_JSON_STRING && val->u.str.ptr) {
    if (strcmp(val->u.str.ptr, "true") == 0 || strcmp(val->u.str.ptr, "1") == 0 ||
        strcmp(val->u.str.ptr, "yes") == 0) return 1;
    if (strcmp(val->u.str.ptr, "false") == 0 || strcmp(val->u.str.ptr, "0") == 0 ||
        strcmp(val->u.str.ptr, "no") == 0 || val->u.str.ptr[0] == '\0') return 0;
  }
  return fallback;
}

void ani_json_to_str(const ani_json_val_t * val, char * out, size_t out_sz) {
  if (!out || out_sz == 0) return;
  out[0] = '\0';
  if (!val) return;
  switch (val->type) {
    case ANI_JSON_STRING:
      snprintf(out, out_sz, "%s", val->u.str.ptr ? val->u.str.ptr : "");
      break;
    case ANI_JSON_BOOL:
      snprintf(out, out_sz, "%s", val->u.boolean ? "1" : "0");
      break;
    case ANI_JSON_NUMBER:
      if (val->u.num.is_int) {
        snprintf(out, out_sz, "%lld", (long long) val->u.num.ival);
      } else {
        snprintf(out, out_sz, "%.6g", val->u.num.dval);
      }
      break;
    default:
      break;
  }
}
