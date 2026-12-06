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

#include "ani_wizard_eval.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char * wiz_strdup(const char * s) {
  if (!s) s = "";
  size_t n = strlen(s) + 1;
  char * p = (char *) malloc(n);
  if (p) memcpy(p, s, n);
  return p;
}

void ani_wiz_state_init(ani_wiz_state_t * st) {
  if (!st) return;
  st->entries = NULL;
  st->count   = 0;
  st->cap     = 0;
}

void ani_wiz_state_free(ani_wiz_state_t * st) {
  if (!st) return;
  for (size_t i = 0; i < st->count; i++) {
    free(st->entries[i].key);
    free(st->entries[i].val);
  }
  free(st->entries);
  st->entries = NULL;
  st->count   = 0;
  st->cap     = 0;
}

int ani_wiz_state_set(ani_wiz_state_t * st, const char * key, const char * val, int is_internal) {
  if (!st || !key || !key[0]) return 0;
  if (!val) val = "";

  for (size_t i = 0; i < st->count; i++) {
    if (strcmp(st->entries[i].key, key) == 0) {
      char * nv = wiz_strdup(val);
      if (!nv) return 0;
      free(st->entries[i].val);
      st->entries[i].val = nv;
      if (!is_internal) {
        st->entries[i].is_internal = 0;
      }
      return 1;
    }
  }

  if (st->count == st->cap) {
    size_t ncap = (st->cap == 0) ? 16 : (st->cap * 2);
    ani_wiz_entry_t * ne = (ani_wiz_entry_t *) realloc(st->entries, ncap * sizeof(ani_wiz_entry_t));
    if (!ne) return 0;
    st->entries = ne;
    st->cap     = ncap;
  }

  char * nk = wiz_strdup(key);
  char * nv = wiz_strdup(val);
  if (!nk || !nv) {
    free(nk);
    free(nv);
    return 0;
  }
  st->entries[st->count].key         = nk;
  st->entries[st->count].val         = nv;
  st->entries[st->count].is_internal = is_internal ? 1 : 0;
  st->count++;
  return 1;
}

const char * ani_wiz_state_get(const ani_wiz_state_t * st, const char * key) {
  if (!st || !key) return NULL;
  for (size_t i = 0; i < st->count; i++) {
    if (strcmp(st->entries[i].key, key) == 0) {
      return st->entries[i].val;
    }
  }
  return NULL;
}

int ani_wiz_state_has(const ani_wiz_state_t * st, const char * key) {
  return ani_wiz_state_get(st, key) != NULL;
}

/* ======================== Condition Evaluator ======================== */

typedef struct {
  const ani_wiz_state_t * st;
  const char * s;
  size_t pos;
  int depth;
} cond_parser_t;

static void cp_ws(cond_parser_t * p) {
  while (p->s[p->pos] && isspace((unsigned char) p->s[p->pos])) p->pos++;
}

static int cp_is_truthy(const char * v) {
  if (!v || !v[0]) return 0;
  if (strcmp(v, "0") == 0 || strcmp(v, "false") == 0 || strcmp(v, "no") == 0 || strcmp(v, "off") == 0) {
    return 0;
  }
  return 1;
}

static int cp_parse_num(const char * s, double * out) {
  if (!s || !s[0]) return 0;
  char * endp = NULL;
  double v = strtod(s, &endp);
  if (!endp || endp == s) return 0;
  while (*endp && isspace((unsigned char) *endp)) endp++;
  if (*endp != '\0') return 0;
  *out = v;
  return 1;
}

/* Read an operand token (quoted string or bare identifier/literal).
 * Returns 1 if token was quoted literal, 2 if numeric/bool literal, 3 if identifier, 0 on error. */
static int cp_read_atom(cond_parser_t * p, char * out, size_t out_sz) {
  cp_ws(p);
  out[0] = '\0';
  char c = p->s[p->pos];
  if (!c) return 0;

  if (c == '"' || c == '\'') {
    char q = c;
    p->pos++;
    size_t n = 0;
    while (p->s[p->pos] && p->s[p->pos] != q) {
      char ch = p->s[p->pos++];
      if (ch == '\\' && p->s[p->pos]) {
        ch = p->s[p->pos++];
      }
      if (n + 1 < out_sz) out[n++] = ch;
    }
    if (p->s[p->pos] == q) p->pos++;
    out[n] = '\0';
    return 1;
  }

  size_t n = 0;
  while (p->s[p->pos]) {
    char ch = p->s[p->pos];
    if (isspace((unsigned char) ch) || ch == ')' || ch == '(' ||
        ch == '&' || ch == '|' || ch == '!' || ch == '=' ||
        ch == '<' || ch == '>' || ch == '~') {
      break;
    }
    if (n + 1 < out_sz) out[n++] = ch;
    p->pos++;
  }
  out[n] = '\0';
  if (n == 0) return 0;

  if (strcmp(out, "true") == 0 || strcmp(out, "false") == 0) return 2;
  double dummy;
  if (cp_parse_num(out, &dummy)) return 2;
  return 3;
}

static void cp_resolve_operand(const ani_wiz_state_t * st, int kind, const char * tok,
                               char * out, size_t out_sz, int prefer_var) {
  if (kind == 1) {
    snprintf(out, out_sz, "%s", tok);
    return;
  }
  if (kind == 2) {
    if (strcmp(tok, "true") == 0)       snprintf(out, out_sz, "1");
    else if (strcmp(tok, "false") == 0) snprintf(out, out_sz, "0");
    else                                snprintf(out, out_sz, "%s", tok);
    return;
  }
  /* Identifier: check state table; on RHS allow bare enum literal if not a defined key */
  const char * v = ani_wiz_state_get(st, tok);
  if (v != NULL) {
    snprintf(out, out_sz, "%s", v);
  } else if (prefer_var) {
    out[0] = '\0';
  } else {
    snprintf(out, out_sz, "%s", tok);
  }
}

static int cp_parse_or(cond_parser_t * p);

static int cp_parse_primary(cond_parser_t * p) {
  cp_ws(p);
  if (p->depth > 32) return 0;

  if (p->s[p->pos] == '!') {
    p->pos++;
    p->depth++;
    int v = !cp_parse_primary(p);
    p->depth--;
    return v;
  }

  if (p->s[p->pos] == '(') {
    p->pos++;
    p->depth++;
    int v = cp_parse_or(p);
    p->depth--;
    cp_ws(p);
    if (p->s[p->pos] == ')') p->pos++;
    return v;
  }

  char lhs_tok[256];
  int lhs_kind = cp_read_atom(p, lhs_tok, sizeof(lhs_tok));
  if (lhs_kind == 0) return 0;

  cp_ws(p);
  int op = 0; /* 1:== 2:!= 3:>= 4:<= 5:> 6:< 7:~= */
  if (p->s[p->pos] == '=' && p->s[p->pos + 1] == '=')      { op = 1; p->pos += 2; }
  else if (p->s[p->pos] == '!' && p->s[p->pos + 1] == '=') { op = 2; p->pos += 2; }
  else if (p->s[p->pos] == '>' && p->s[p->pos + 1] == '=') { op = 3; p->pos += 2; }
  else if (p->s[p->pos] == '<' && p->s[p->pos + 1] == '=') { op = 4; p->pos += 2; }
  else if (p->s[p->pos] == '~' && p->s[p->pos + 1] == '=') { op = 7; p->pos += 2; }
  else if (p->s[p->pos] == '>')                            { op = 5; p->pos += 1; }
  else if (p->s[p->pos] == '<')                            { op = 6; p->pos += 1; }

  char lhs_val[256];
  cp_resolve_operand(p->st, lhs_kind, lhs_tok, lhs_val, sizeof(lhs_val), 1);

  if (op == 0) {
    return cp_is_truthy(lhs_val);
  }

  char rhs_tok[256];
  int rhs_kind = cp_read_atom(p, rhs_tok, sizeof(rhs_tok));
  char rhs_val[256];
  if (rhs_kind == 0) {
    rhs_val[0] = '\0';
  } else {
    cp_resolve_operand(p->st, rhs_kind, rhs_tok, rhs_val, sizeof(rhs_val), 0);
  }

  if (op == 1) return strcmp(lhs_val, rhs_val) == 0;
  if (op == 2) return strcmp(lhs_val, rhs_val) != 0;
  if (op == 7) return (rhs_val[0] != '\0' && strstr(lhs_val, rhs_val) != NULL) ? 1 : 0;

  double a = 0.0, b = 0.0;
  if (cp_parse_num(lhs_val, &a) && cp_parse_num(rhs_val, &b)) {
    if (op == 3) return a >= b;
    if (op == 4) return a <= b;
    if (op == 5) return a >  b;
    if (op == 6) return a <  b;
  }
  int cmp = strcmp(lhs_val, rhs_val);
  if (op == 3) return cmp >= 0;
  if (op == 4) return cmp <= 0;
  if (op == 5) return cmp >  0;
  if (op == 6) return cmp <  0;
  return 0;
}

static int cp_parse_and(cond_parser_t * p) {
  int left = cp_parse_primary(p);
  for (;;) {
    cp_ws(p);
    if (p->s[p->pos] == '&' && p->s[p->pos + 1] == '&') {
      p->pos += 2;
      int right = cp_parse_primary(p);
      left = (left && right) ? 1 : 0;
    } else {
      break;
    }
  }
  return left;
}

static int cp_parse_or(cond_parser_t * p) {
  int left = cp_parse_and(p);
  for (;;) {
    cp_ws(p);
    if (p->s[p->pos] == '|' && p->s[p->pos + 1] == '|') {
      p->pos += 2;
      int right = cp_parse_and(p);
      left = (left || right) ? 1 : 0;
    } else {
      break;
    }
  }
  return left;
}

int ani_wiz_eval_cond(const ani_wiz_state_t * st, const char * expr) {
  if (!expr) return 1;
  while (*expr && isspace((unsigned char) *expr)) expr++;
  if (*expr == '\0') return 1;

  cond_parser_t p;
  p.st    = st;
  p.s     = expr;
  p.pos   = 0;
  p.depth = 0;
  return cp_parse_or(&p) ? 1 : 0;
}

/* ======================== Template Interpolation ======================== */

void ani_wiz_interpolate(const ani_wiz_state_t * st, const char * src, char * out, size_t out_sz) {
  if (!out || out_sz == 0) return;
  out[0] = '\0';
  if (!src) return;

  size_t w = 0;
  size_t i = 0;
  while (src[i] && w + 1 < out_sz) {
    if (src[i] == '{' && src[i + 1] == '{') {
      const char * end = strstr(src + i + 2, "}}");
      if (end) {
        size_t tlen = (size_t) (end - (src + i + 2));
        char spec[256];
        if (tlen >= sizeof(spec)) tlen = sizeof(spec) - 1;
        memcpy(spec, src + i + 2, tlen);
        spec[tlen] = '\0';

        char * bar = strchr(spec, '|');
        const char * fallback = "";
        if (bar) {
          *bar = '\0';
          fallback = bar + 1;
        }
        /* Trim spaces around key */
        char * k = spec;
        while (*k && isspace((unsigned char) *k)) k++;
        char * ke = k + strlen(k);
        while (ke > k && isspace((unsigned char) *(ke - 1))) *(--ke) = '\0';

        const char * val = ani_wiz_state_get(st, k);
        const char * rep = (val && val[0]) ? val : fallback;
        while (*rep && w + 1 < out_sz) {
          out[w++] = *rep++;
        }
        i = (size_t) ((end + 2) - src);
        continue;
      }
    }
    out[w++] = src[i++];
  }
  out[w] = '\0';
}

/* ======================== Serializers (.prop & install.env) ======================== */

int ani_wiz_write_prop(const ani_wiz_state_t * st, const char * filepath, int include_internal) {
  if (!st || !filepath || !filepath[0]) return 0;
  FILE * fp = fopen(filepath, "wb");
  if (!fp) return 0;

  for (size_t i = 0; i < st->count; i++) {
    if (!include_internal && st->entries[i].is_internal) continue;
    const char * k = st->entries[i].key;
    const char * v = st->entries[i].val;
    /* Strip CR/LF from value so .prop stays strictly single-line per entry */
    fprintf(fp, "%s=", k);
    for (const char * p = v; *p; p++) {
      if (*p == '\r' || *p == '\n') fputc(' ', fp);
      else fputc(*p, fp);
    }
    fputc('\n', fp);
  }
  fclose(fp);
  return 1;
}

static void wiz_sanitize_env_key(const char * src, char * dst, size_t dst_sz) {
  size_t w = 0;
  for (size_t i = 0; src[i] && w + 1 < dst_sz; i++) {
    unsigned char c = (unsigned char) src[i];
    if (isalnum(c) || c == '_') {
      dst[w++] = (char) toupper(c);
    } else {
      dst[w++] = '_';
    }
  }
  if (w == 0 && dst_sz > 1) {
    dst[w++] = '_';
  }
  if (isdigit((unsigned char) dst[0])) {
    if (w + 1 < dst_sz) {
      memmove(dst + 1, dst, w);
      dst[0] = '_';
      w++;
    } else {
      dst[0] = '_';
    }
  }
  dst[w] = '\0';
}

int ani_wiz_write_env(const ani_wiz_state_t * st, const char * filepath, int include_internal) {
  if (!st || !filepath || !filepath[0]) return 0;
  FILE * fp = fopen(filepath, "wb");
  if (!fp) return 0;

  fprintf(fp, "# Generated by AROMA-Next-Installer Declarative Wizard\n");
  for (size_t i = 0; i < st->count; i++) {
    if (!include_internal && st->entries[i].is_internal) continue;
    char skey[128];
    wiz_sanitize_env_key(st->entries[i].key, skey, sizeof(skey));
    fprintf(fp, "export %s='", skey);
    for (const char * p = st->entries[i].val; *p; p++) {
      if (*p == '\'') {
        fputs("'\\''", fp);
      } else if (*p == '\r') {
        /* skip CR */
      } else {
        fputc(*p, fp);
      }
    }
    fputs("'\n", fp);
  }
  fclose(fp);
  return 1;
}
