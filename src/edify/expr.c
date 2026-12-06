/*
 * Copyright (C) 2009 The Android Open Source Project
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

#include <string.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#ifndef _WIN32
#include <unistd.h>
#else
static unsigned int sleep(unsigned int s) { (void) s; return 0; }
#endif

#include "expr.h"

static char * edify_strdup(const char * s) {
  if (!s) s = "";
  size_t n = strlen(s) + 1;
  char * p = (char *) malloc(n);
  if (p) memcpy(p, s, n);
  return p;
}

int BooleanString(const char * s) {
  return (s != NULL && s[0] != '\0');
}

char * Evaluate(State * state, Expr * expr) {
  if (!expr || !expr->fn) {
    return NULL;
  }
  Value * v = expr->fn(expr->name, state, expr->argc, expr->argv);
  if (v == NULL) {
    return NULL;
  }
  if (v->type != VAL_STRING) {
    ErrorAbort(state, "expecting string, got value type %d", v->type);
    FreeValue(v);
    return NULL;
  }
  char * result = v->data;
  free(v);
  return result;
}

Value * EvaluateValue(State * state, Expr * expr) {
  if (!expr || !expr->fn) {
    return NULL;
  }
  return expr->fn(expr->name, state, expr->argc, expr->argv);
}

Value * StringValue(char * str) {
  if (str == NULL) {
    return NULL;
  }
  Value * v = (Value *) malloc(sizeof(Value));
  if (!v) {
    free(str);
    return NULL;
  }
  v->type = VAL_STRING;
  v->size = (ssize_t) strlen(str);
  v->data = str;
  return v;
}

void FreeValue(Value * v) {
  if (v == NULL) {
    return;
  }
  free(v->data);
  free(v);
}

void FreeExpr(Expr * expr) {
  if (expr == NULL) {
    return;
  }
  for (int i = 0; i < expr->argc; ++i) {
    FreeExpr(expr->argv[i]);
  }
  free(expr->argv);
  if (expr->name_owned) {
    free(expr->name);
  }
  free(expr);
}

Value * ConcatFn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name;
  if (argc <= 0) {
    return StringValue(edify_strdup(""));
  }

  char ** strings = (char **) calloc((size_t) argc, sizeof(char *));
  size_t * lens   = (size_t *) calloc((size_t) argc, sizeof(size_t));
  if (!strings || !lens) {
    free(strings);
    free(lens);
    return ErrorAbort(state, "concat: out of memory");
  }

  char * result = NULL;
  size_t total_len = 0;

  for (int i = 0; i < argc; ++i) {
    strings[i] = Evaluate(state, argv[i]);
    if (strings[i] == NULL) {
      goto done;
    }
    lens[i] = strlen(strings[i]);
    total_len += lens[i];
  }

  result = (char *) malloc(total_len + 1);
  if (!result) {
    ErrorAbort(state, "concat: out of memory");
    goto done;
  }

  size_t p = 0;
  for (int i = 0; i < argc; ++i) {
    if (lens[i] > 0) {
      memcpy(result + p, strings[i], lens[i]);
      p += lens[i];
    }
  }
  result[p] = '\0';

done:
  for (int i = 0; i < argc; ++i) {
    free(strings[i]);
  }
  free(strings);
  free(lens);
  return StringValue(result);
}

Value * IfElseFn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name;
  if (argc != 2 && argc != 3) {
    return ErrorAbort(state, "ifelse expects 2 or 3 arguments, got %d", argc);
  }

  char * cond = Evaluate(state, argv[0]);
  if (cond == NULL) {
    return NULL;
  }

  if (BooleanString(cond)) {
    free(cond);
    return EvaluateValue(state, argv[1]);
  }
  if (argc == 3) {
    free(cond);
    return EvaluateValue(state, argv[2]);
  }
  return StringValue(cond);
}

Value * AbortFn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name;
  char * msg = NULL;
  if (argc > 0) {
    msg = Evaluate(state, argv[0]);
  }
  free(state->errmsg);
  state->errmsg = msg ? msg : edify_strdup("called abort()");
  return NULL;
}

Value * AssertFn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name;
  for (int i = 0; i < argc; ++i) {
    char * v = Evaluate(state, argv[i]);
    if (v == NULL) {
      return NULL;
    }
    int b = BooleanString(v);
    free(v);

    if (!b) {
      size_t script_len = state->script ? strlen(state->script) : 0;
      int start = argv[i]->start;
      int end   = argv[i]->end;
      if (start < 0) start = 0;
      if (end < start) end = start;
      if ((size_t) start > script_len) start = (int) script_len;
      if ((size_t) end > script_len)   end   = (int) script_len;
      size_t len = (size_t) (end - start);

      const char * prefix = "assert failed: ";
      size_t prefix_len = strlen(prefix);
      char * err_src = (char *) malloc(prefix_len + len + 1);
      if (err_src) {
        memcpy(err_src, prefix, prefix_len);
        if (len > 0 && state->script) {
          memcpy(err_src + prefix_len, state->script + start, len);
        }
        err_src[prefix_len + len] = '\0';
      }
      free(state->errmsg);
      state->errmsg = err_src;
      return NULL;
    }
  }
  return StringValue(edify_strdup(""));
}

Value * SleepFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s() expects 1 argument, got %d", name, argc);
  }
  char * val = Evaluate(state, argv[0]);
  if (val == NULL) {
    return NULL;
  }
  long v = strtol(val, NULL, 10);
  if (v > 0) {
    sleep((unsigned int) v);
  }
  return StringValue(val);
}

Value * StdoutFn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name;
  for (int i = 0; i < argc; ++i) {
    char * v = Evaluate(state, argv[i]);
    if (v == NULL) {
      return NULL;
    }
    fputs(v, stdout);
    free(v);
  }
  return StringValue(edify_strdup(""));
}

Value * LogicalAndFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s expects 2 arguments, got %d", name, argc);
  }
  char * left = Evaluate(state, argv[0]);
  if (left == NULL) {
    return NULL;
  }
  if (BooleanString(left)) {
    free(left);
    return EvaluateValue(state, argv[1]);
  }
  return StringValue(left);
}

Value * LogicalOrFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s expects 2 arguments, got %d", name, argc);
  }
  char * left = Evaluate(state, argv[0]);
  if (left == NULL) {
    return NULL;
  }
  if (!BooleanString(left)) {
    free(left);
    return EvaluateValue(state, argv[1]);
  }
  return StringValue(left);
}

Value * LogicalNotFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 1) {
    return ErrorAbort(state, "%s expects 1 argument, got %d", name, argc);
  }
  char * val = Evaluate(state, argv[0]);
  if (val == NULL) {
    return NULL;
  }
  bool bv = BooleanString(val) != 0;
  free(val);
  return StringValue(edify_strdup(bv ? "" : "t"));
}

Value * SubstringFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s() expects 2 arguments, got %d", name, argc);
  }
  char * needle = Evaluate(state, argv[0]);
  if (needle == NULL) {
    return NULL;
  }
  char * haystack = Evaluate(state, argv[1]);
  if (haystack == NULL) {
    free(needle);
    return NULL;
  }
  char * result = edify_strdup(strstr(haystack, needle) ? "t" : "");
  free(needle);
  free(haystack);
  return StringValue(result);
}

Value * EqualityFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s expects 2 arguments, got %d", name, argc);
  }
  char * left = Evaluate(state, argv[0]);
  if (left == NULL) {
    return NULL;
  }
  char * right = Evaluate(state, argv[1]);
  if (right == NULL) {
    free(left);
    return NULL;
  }
  char * result = edify_strdup(strcmp(left, right) == 0 ? "t" : "");
  free(left);
  free(right);
  return StringValue(result);
}

Value * InequalityFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s expects 2 arguments, got %d", name, argc);
  }
  char * left = Evaluate(state, argv[0]);
  if (left == NULL) {
    return NULL;
  }
  char * right = Evaluate(state, argv[1]);
  if (right == NULL) {
    free(left);
    return NULL;
  }
  char * result = edify_strdup(strcmp(left, right) != 0 ? "t" : "");
  free(left);
  free(right);
  return StringValue(result);
}

Value * SequenceFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "%s expects 2 arguments, got %d", name, argc);
  }
  Value * left = EvaluateValue(state, argv[0]);
  if (left == NULL) {
    return NULL;
  }
  FreeValue(left);
  return EvaluateValue(state, argv[1]);
}

Value * LessThanIntFn(const char * name, State * state, int argc, Expr * argv[]) {
  (void) name;
  if (argc != 2) {
    return ErrorAbort(state, "less_than_int expects 2 arguments, got %d", argc);
  }
  char * left = NULL;
  char * right = NULL;
  if (ReadArgs(state, argv, 2, &left, &right) < 0) {
    return NULL;
  }

  bool result = false;
  char * end = NULL;
  long l_int = strtol(left, &end, 10);
  if (left[0] == '\0' || *end != '\0') {
    fprintf(stderr, "[%s] is not an int\n", left);
    goto done;
  }
  long r_int = strtol(right, &end, 10);
  if (right[0] == '\0' || *end != '\0') {
    fprintf(stderr, "[%s] is not an int\n", right);
    goto done;
  }
  result = (l_int < r_int);

done:
  free(left);
  free(right);
  return StringValue(edify_strdup(result ? "t" : ""));
}

Value * GreaterThanIntFn(const char * name, State * state, int argc, Expr * argv[]) {
  if (argc != 2) {
    return ErrorAbort(state, "greater_than_int expects 2 arguments, got %d", argc);
  }
  Expr * temp[2] = { argv[1], argv[0] };
  return LessThanIntFn(name, state, 2, temp);
}

Value * Literal(const char * name, State * state, int argc, Expr * argv[]) {
  (void) state;
  (void) argc;
  (void) argv;
  return StringValue(edify_strdup(name ? name : ""));
}

Expr * Build(Function fn, YYLTYPE loc, int count, ...) {
  va_list v;
  va_start(v, count);
  Expr * e = (Expr *) calloc(1, sizeof(Expr));
  if (!e) {
    va_end(v);
    return NULL;
  }
  e->fn         = fn;
  e->name       = "(operator)";
  e->name_owned = 0;
  e->argc       = count;
  e->argv       = (count > 0) ? (Expr **) malloc((size_t) count * sizeof(Expr *)) : NULL;
  if (count > 0 && !e->argv) {
    va_end(v);
    free(e);
    return NULL;
  }
  for (int i = 0; i < count; ++i) {
    e->argv[i] = va_arg(v, Expr *);
  }
  va_end(v);
  e->start = loc.start;
  e->end   = loc.end;
  return e;
}

/* -----------------------------------------------------------------
 *   Function Registration Table (sorted for O(log N) bsearch lookup)
 * ----------------------------------------------------------------- */

static int fn_entries = 0;
static int fn_size    = 0;
static int fn_sorted  = 0;
NamedFunction * fn_table = NULL;

void RegisterFunction(const char * name, Function fn) {
  if (!name || !fn) return;

  /* Update in-place if already registered (safe across repeated registrations) */
  for (int i = 0; i < fn_entries; ++i) {
    if (strcmp(fn_table[i].name, name) == 0) {
      fn_table[i].fn = fn;
      return;
    }
  }

  if (fn_entries >= fn_size) {
    int nsize = (fn_size == 0) ? 32 : (fn_size * 2);
    NamedFunction * nt = (NamedFunction *) realloc(fn_table, (size_t) nsize * sizeof(NamedFunction));
    if (!nt) return;
    fn_table = nt;
    fn_size  = nsize;
  }
  fn_table[fn_entries].name = name;
  fn_table[fn_entries].fn   = fn;
  ++fn_entries;
  fn_sorted = 0;
}

static int fn_entry_compare(const void * a, const void * b) {
  const char * na = ((const NamedFunction *) a)->name;
  const char * nb = ((const NamedFunction *) b)->name;
  return strcmp(na, nb);
}

void FinishRegistration(void) {
  if (fn_table && fn_entries > 1) {
    qsort(fn_table, (size_t) fn_entries, sizeof(NamedFunction), fn_entry_compare);
  }
  fn_sorted = 1;
}

Function FindFunction(const char * name) {
  if (!name || !fn_table || fn_entries <= 0) {
    return NULL;
  }
  if (!fn_sorted) {
    FinishRegistration();
  }
  NamedFunction key;
  key.name = name;
  key.fn   = NULL;
  NamedFunction * nf = (NamedFunction *) bsearch(
      &key, fn_table, (size_t) fn_entries, sizeof(NamedFunction), fn_entry_compare);
  return nf ? nf->fn : NULL;
}

void RegisterBuiltins(void) {
  RegisterFunction("ifelse", IfElseFn);
  RegisterFunction("abort", AbortFn);
  RegisterFunction("assert", AssertFn);
  RegisterFunction("concat", ConcatFn);
  RegisterFunction("is_substring", SubstringFn);
  RegisterFunction("stdout", StdoutFn);
  RegisterFunction("sleep", SleepFn);
  RegisterFunction("less_than_int", LessThanIntFn);
  RegisterFunction("greater_than_int", GreaterThanIntFn);
}

/* -----------------------------------------------------------------
 *   Convenience argument evaluation helpers
 * ----------------------------------------------------------------- */

int ReadArgs(State * state, Expr * argv[], int count, ...) {
  if (count <= 0) return 0;
  char ** args = (char **) malloc((size_t) count * sizeof(char *));
  if (!args) return -1;

  va_list v;
  va_start(v, count);
  for (int i = 0; i < count; ++i) {
    args[i] = Evaluate(state, argv[i]);
    if (args[i] == NULL) {
      va_end(v);
      for (int j = 0; j < i; ++j) free(args[j]);
      free(args);
      return -1;
    }
    *(va_arg(v, char **)) = args[i];
  }
  va_end(v);
  free(args);
  return 0;
}

int ReadValueArgs(State * state, Expr * argv[], int count, ...) {
  if (count <= 0) return 0;
  Value ** args = (Value **) malloc((size_t) count * sizeof(Value *));
  if (!args) return -1;

  va_list v;
  va_start(v, count);
  for (int i = 0; i < count; ++i) {
    args[i] = EvaluateValue(state, argv[i]);
    if (args[i] == NULL) {
      va_end(v);
      for (int j = 0; j < i; ++j) FreeValue(args[j]);
      free(args);
      return -1;
    }
    *(va_arg(v, Value **)) = args[i];
  }
  va_end(v);
  free(args);
  return 0;
}

char ** ReadVarArgs(State * state, int argc, Expr * argv[]) {
  if (argc <= 0) {
    return (char **) calloc(1, sizeof(char *));
  }
  char ** args = (char **) malloc((size_t) argc * sizeof(char *));
  if (!args) return NULL;

  for (int i = 0; i < argc; ++i) {
    args[i] = Evaluate(state, argv[i]);
    if (args[i] == NULL) {
      for (int j = 0; j < i; ++j) free(args[j]);
      free(args);
      return NULL;
    }
  }
  return args;
}

Value ** ReadValueVarArgs(State * state, int argc, Expr * argv[]) {
  if (argc <= 0) {
    return (Value **) calloc(1, sizeof(Value *));
  }
  Value ** args = (Value **) malloc((size_t) argc * sizeof(Value *));
  if (!args) return NULL;

  for (int i = 0; i < argc; ++i) {
    args[i] = EvaluateValue(state, argv[i]);
    if (args[i] == NULL) {
      for (int j = 0; j < i; ++j) FreeValue(args[j]);
      free(args);
      return NULL;
    }
  }
  return args;
}

Value * ErrorAbort(State * state, const char * format, ...) {
  char * buffer = (char *) malloc(4096);
  if (buffer) {
    va_list v;
    va_start(v, format);
    vsnprintf(buffer, 4096, format, v);
    va_end(v);
  }
  free(state->errmsg);
  state->errmsg = buffer;
  return NULL;
}
