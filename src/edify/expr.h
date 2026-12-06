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

#ifndef _EXPRESSION_H
#define _EXPRESSION_H

#include <stddef.h>
#include <sys/types.h>
#include "yydefs.h"

#define MAX_STRING_LEN 262144

typedef struct Expr Expr;

typedef struct {
  /* Optional pointer to app-specific data; the core of edify never uses this value. */
  void * cookie;

  /* The source of the original script (NUL-terminated). */
  char * script;

  /* Error message returned if evaluation aborts (NULL or malloc'd string). */
  char * errmsg;
} State;

#define VAL_STRING  1  /* data is NUL-terminated; size does not count NUL */
#define VAL_BLOB    2

typedef struct {
  int type;
  ssize_t size;
  char * data;
} Value;

typedef Value * (*Function)(const char * name, State * state,
                            int argc, Expr * argv[]);

struct Expr {
  Function fn;
  char * name;
  int argc;
  Expr ** argv;
  int start, end;
  unsigned char name_owned;
};

/* Evaluate an Expr to a Value (caller owns returned Value). */
Value * EvaluateValue(State * state, Expr * expr);

/* Evaluate an Expr to a string (caller owns returned char*). */
char * Evaluate(State * state, Expr * expr);

/* Recursively free an entire parsed Expr AST. */
void FreeExpr(Expr * expr);

/* Literal & operator built-ins */
Value * Literal(const char * name, State * state, int argc, Expr * argv[]);
Value * ConcatFn(const char * name, State * state, int argc, Expr * argv[]);
Value * LogicalAndFn(const char * name, State * state, int argc, Expr * argv[]);
Value * LogicalOrFn(const char * name, State * state, int argc, Expr * argv[]);
Value * LogicalNotFn(const char * name, State * state, int argc, Expr * argv[]);
Value * SubstringFn(const char * name, State * state, int argc, Expr * argv[]);
Value * EqualityFn(const char * name, State * state, int argc, Expr * argv[]);
Value * InequalityFn(const char * name, State * state, int argc, Expr * argv[]);
Value * SequenceFn(const char * name, State * state, int argc, Expr * argv[]);

Expr * Build(Function fn, YYLTYPE loc, int count, ...);

/* Global builtins registered by RegisterBuiltins(). */
Value * IfElseFn(const char * name, State * state, int argc, Expr * argv[]);
Value * AssertFn(const char * name, State * state, int argc, Expr * argv[]);
Value * AbortFn(const char * name, State * state, int argc, Expr * argv[]);

typedef struct {
  const char * name;
  Function fn;
} NamedFunction;

void     RegisterFunction(const char * name, Function fn);
void     RegisterBuiltins(void);
void     FinishRegistration(void);
Function FindFunction(const char * name);

/* Convenience argument helpers */
int       ReadArgs(State * state, Expr * argv[], int count, ...);
int       ReadValueArgs(State * state, Expr * argv[], int count, ...);
char **   ReadVarArgs(State * state, int argc, Expr * argv[]);
Value **  ReadValueVarArgs(State * state, int argc, Expr * argv[]);

Value * ErrorAbort(State * state, const char * format, ...);
Value * StringValue(char * str);
void    FreeValue(Value * v);

/* Reentrant-safe Edify scanner/parser entry points */
void         yy_scan_string(const char * str);
int          yyparse(Expr ** root, int * error_count);
int          yyErrLine(void);
int          yyErrCol(void);
const char * yyErrMsg(void);

#endif /* _EXPRESSION_H */
