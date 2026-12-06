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

/*
 * Modern Zero-Dependency Handwritten Edify Lexer & Recursive-Descent Parser.
 * Replaces 104 KB of 2009 Flex/Bison generated code (`lex.yy.c` + `parser.c`):
 *   - Eliminates the fixed 1024-byte `string_buffer[MAX_STRING_LEN]` buffer overflow
 *   - Eliminates leaked Flex buffers & stale line/col counters across include()/eval()
 *   - Supports dynamic quoted strings (up to MAX_STRING_LEN = 256 KB), `#` comments
 *     on EOF lines without trailing newline, trailing commas in arglists, and clean
 *     AST cleanup on syntax errors
 *   - 100% grammar- and precedence-compatible with classic 2013-2026 Edify scripts
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "expr.h"
#include "parser.h"

#define EDIFY_MAX_DEPTH 128

typedef enum {
  TOK_EOF = 0,
  TOK_STRING,
  TOK_IF,
  TOK_THEN,
  TOK_ELSE,
  TOK_ENDIF,
  TOK_AND,
  TOK_OR,
  TOK_EQ,
  TOK_NE,
  TOK_SEMI,
  TOK_COMMA,
  TOK_PLUS,
  TOK_BANG,
  TOK_LPAREN,
  TOK_RPAREN,
  TOK_BAD
} edify_tok_type_t;

typedef struct {
  edify_tok_type_t type;
  char * text;     /* Owned for TOK_STRING; NULL otherwise */
  int start;
  int end;
  int line;
  int col;
  unsigned char was_quoted;
} edify_tok_t;

typedef struct {
  const char * src;
  size_t len;
  size_t pos;
  int line;
  int col;
  int depth;
  int error_count;
  int err_line;
  int err_col;
  char err_msg[256];
  edify_tok_t cur;
} edify_parser_t;

static const char * g_pending_script = NULL;
static int  g_errline = -1;
static int  g_errcol  = -1;
static char g_errmsg[256] = {0};

void yy_scan_string(const char * str) {
  g_pending_script = str;
}

int yyErrLine(void) {
  return g_errline;
}

int yyErrCol(void) {
  return g_errcol;
}

const char * yyErrMsg(void) {
  return g_errmsg;
}

static void ep_record_err(edify_parser_t * p, int line, int col, const char * msg) {
  if (p->err_line < 0) {
    p->err_line = line;
    p->err_col  = col;
    snprintf(p->err_msg, sizeof(p->err_msg), "%s", msg ? msg : "syntax error");
  }
  p->error_count++;
  printf("line %d col %d: %s\n", line, col, msg ? msg : "syntax error");
}

static inline char ep_peek(const edify_parser_t * p) {
  return (p->pos < p->len) ? p->src[p->pos] : '\0';
}

static inline char ep_get(edify_parser_t * p) {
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

static int ep_hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

static int ep_is_word_char(unsigned char c) {
  return isalnum(c) || c == '_' || c == ':' || c == '/' || c == '.';
}

static int ep_buf_append(char ** buf, size_t * len, size_t * cap, char c) {
  if (*len >= MAX_STRING_LEN) return 0;
  if (*len + 2 > *cap) {
    size_t ncap = (*cap == 0) ? 128 : (*cap * 2);
    if (ncap > MAX_STRING_LEN + 2) ncap = MAX_STRING_LEN + 2;
    char * nb = (char *) realloc(*buf, ncap);
    if (!nb) return 0;
    *buf = nb;
    *cap = ncap;
  }
  (*buf)[(*len)++] = c;
  (*buf)[*len] = '\0';
  return 1;
}

static void ep_tok_clear(edify_tok_t * t) {
  free(t->text);
  t->text = NULL;
  t->type = TOK_EOF;
  t->was_quoted = 0;
}

static void ep_skip_ws_and_comments(edify_parser_t * p) {
  while (p->pos < p->len) {
    char c = p->src[p->pos];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      ep_get(p);
      continue;
    }
    if (c == '#') {
      while (p->pos < p->len && p->src[p->pos] != '\n') {
        ep_get(p);
      }
      if (p->pos < p->len && p->src[p->pos] == '\n') {
        ep_get(p);
      }
      continue;
    }
    break;
  }
}

static void ep_next_token(edify_parser_t * p) {
  ep_tok_clear(&p->cur);
  ep_skip_ws_and_comments(p);

  p->cur.start = (int) p->pos;
  p->cur.line  = p->line;
  p->cur.col   = p->col;

  if (p->pos >= p->len) {
    p->cur.type = TOK_EOF;
    p->cur.end  = (int) p->pos;
    return;
  }

  char c = ep_peek(p);

  /* Quoted string literal (dynamic buffer — no 1024-byte overflow!) */
  if (c == '"') {
    int start_line = p->line;
    int start_col  = p->col;
    ep_get(p); /* consume opening '"' */
    size_t len = 0, cap = 128;
    char * buf = (char *) malloc(cap);
    if (!buf) {
      ep_record_err(p, start_line, start_col, "out of memory reading string");
      p->cur.type = TOK_BAD;
      p->cur.end  = (int) p->pos;
      return;
    }
    buf[0] = '\0';

    int closed = 0;
    while (p->pos < p->len) {
      char ch = ep_get(p);
      if (ch == '"') {
        closed = 1;
        break;
      }
      if (ch == '\\' && p->pos < p->len) {
        char esc = ep_peek(p);
        if (esc == 'n')      { ep_get(p); ch = '\n'; }
        else if (esc == 't') { ep_get(p); ch = '\t'; }
        else if (esc == '"') { ep_get(p); ch = '"';  }
        else if (esc == '\\'){ ep_get(p); ch = '\\'; }
        else if (esc == 'x' && p->pos + 2 < p->len) {
          int hi = ep_hex(p->src[p->pos + 1]);
          int lo = ep_hex(p->src[p->pos + 2]);
          if (hi >= 0 && lo >= 0) {
            ep_get(p); ep_get(p); ep_get(p);
            ch = (char) ((hi << 4) | lo);
          }
        }
      }
      if (!ep_buf_append(&buf, &len, &cap, ch)) {
        free(buf);
        ep_record_err(p, start_line, start_col, "string literal exceeds maximum length");
        p->cur.type = TOK_BAD;
        p->cur.end  = (int) p->pos;
        return;
      }
    }

    if (!closed) {
      free(buf);
      ep_record_err(p, start_line, start_col, "unterminated string literal");
      p->cur.type = TOK_BAD;
      p->cur.end  = (int) p->pos;
      return;
    }

    p->cur.type       = TOK_STRING;
    p->cur.text       = buf;
    p->cur.end        = (int) p->pos;
    p->cur.was_quoted = 1;
    return;
  }

  /* Two-character operators */
  if (p->pos + 1 < p->len) {
    char n = p->src[p->pos + 1];
    if (c == '&' && n == '&') { ep_get(p); ep_get(p); p->cur.type = TOK_AND; p->cur.end = (int) p->pos; return; }
    if (c == '|' && n == '|') { ep_get(p); ep_get(p); p->cur.type = TOK_OR;  p->cur.end = (int) p->pos; return; }
    if (c == '=' && n == '=') { ep_get(p); ep_get(p); p->cur.type = TOK_EQ;  p->cur.end = (int) p->pos; return; }
    if (c == '!' && n == '=') { ep_get(p); ep_get(p); p->cur.type = TOK_NE;  p->cur.end = (int) p->pos; return; }
  }

  /* Single-character tokens */
  switch (c) {
    case ';': ep_get(p); p->cur.type = TOK_SEMI;   p->cur.end = (int) p->pos; return;
    case ',': ep_get(p); p->cur.type = TOK_COMMA;  p->cur.end = (int) p->pos; return;
    case '+': ep_get(p); p->cur.type = TOK_PLUS;   p->cur.end = (int) p->pos; return;
    case '!': ep_get(p); p->cur.type = TOK_BANG;   p->cur.end = (int) p->pos; return;
    case '(': ep_get(p); p->cur.type = TOK_LPAREN; p->cur.end = (int) p->pos; return;
    case ')': ep_get(p); p->cur.type = TOK_RPAREN; p->cur.end = (int) p->pos; return;
    default: break;
  }

  /* Bareword identifier / keyword / numeric token: [a-zA-Z0-9_:/.]+ */
  if (ep_is_word_char((unsigned char) c)) {
    size_t start = p->pos;
    while (p->pos < p->len && ep_is_word_char((unsigned char) p->src[p->pos])) {
      ep_get(p);
    }
    size_t wlen = p->pos - start;
    p->cur.end = (int) p->pos;

    if (wlen == 2 && memcmp(p->src + start, "if", 2) == 0)    { p->cur.type = TOK_IF;    return; }
    if (wlen == 4 && memcmp(p->src + start, "then", 4) == 0)  { p->cur.type = TOK_THEN;  return; }
    if (wlen == 4 && memcmp(p->src + start, "else", 4) == 0)  { p->cur.type = TOK_ELSE;  return; }
    if (wlen == 5 && memcmp(p->src + start, "endif", 5) == 0) { p->cur.type = TOK_ENDIF; return; }

    char * w = (char *) malloc(wlen + 1);
    if (!w) {
      ep_record_err(p, p->cur.line, p->cur.col, "out of memory");
      p->cur.type = TOK_BAD;
      return;
    }
    memcpy(w, p->src + start, wlen);
    w[wlen] = '\0';
    p->cur.type = TOK_STRING;
    p->cur.text = w;
    return;
  }

  /* Unexpected character */
  ep_get(p);
  p->cur.type = TOK_BAD;
  p->cur.end  = (int) p->pos;
  ep_record_err(p, p->cur.line, p->cur.col, "unexpected character");
}

/* ======================== Recursive-Descent Grammar ======================== */

static Expr * ep_parse_sequence(edify_parser_t * p);
static Expr * ep_parse_or(edify_parser_t * p);

static int ep_can_end_sequence(edify_tok_type_t t) {
  return (t == TOK_EOF || t == TOK_RPAREN || t == TOK_THEN || t == TOK_ELSE || t == TOK_ENDIF);
}

static Expr * ep_parse_primary(edify_parser_t * p) {
  if (++p->depth > EDIFY_MAX_DEPTH) {
    ep_record_err(p, p->cur.line, p->cur.col, "maximum expression nesting depth exceeded");
    p->depth--;
    return NULL;
  }

  Expr * res = NULL;

  if (p->cur.type == TOK_LPAREN) {
    int start = p->cur.start;
    ep_next_token(p);
    Expr * inner = ep_parse_sequence(p);
    if (!inner) { p->depth--; return NULL; }
    if (p->cur.type != TOK_RPAREN) {
      ep_record_err(p, p->cur.line, p->cur.col, "expected ')'");
      FreeExpr(inner);
      p->depth--;
      return NULL;
    }
    inner->start = start;
    inner->end   = p->cur.end;
    ep_next_token(p);
    p->depth--;
    return inner;
  }

  if (p->cur.type == TOK_IF) {
    int start = p->cur.start;
    ep_next_token(p);
    Expr * cond = ep_parse_sequence(p);
    if (!cond) { p->depth--; return NULL; }

    if (p->cur.type != TOK_THEN) {
      ep_record_err(p, p->cur.line, p->cur.col, "expected 'then' after 'if' condition");
      FreeExpr(cond);
      p->depth--;
      return NULL;
    }
    ep_next_token(p);

    Expr * then_branch = ep_parse_sequence(p);
    if (!then_branch) {
      FreeExpr(cond);
      p->depth--;
      return NULL;
    }

    Expr * else_branch = NULL;
    if (p->cur.type == TOK_ELSE) {
      ep_next_token(p);
      else_branch = ep_parse_sequence(p);
      if (!else_branch) {
        FreeExpr(cond);
        FreeExpr(then_branch);
        p->depth--;
        return NULL;
      }
    }

    if (p->cur.type != TOK_ENDIF) {
      ep_record_err(p, p->cur.line, p->cur.col, "expected 'endif'");
      FreeExpr(cond);
      FreeExpr(then_branch);
      FreeExpr(else_branch);
      p->depth--;
      return NULL;
    }
    YYLTYPE loc = { start, p->cur.end };
    ep_next_token(p);
    res = else_branch
            ? Build(IfElseFn, loc, 3, cond, then_branch, else_branch)
            : Build(IfElseFn, loc, 2, cond, then_branch);
    p->depth--;
    return res;
  }

  if (p->cur.type == TOK_STRING) {
    char * str    = p->cur.text;
    int start     = p->cur.start;
    int end       = p->cur.end;
    int tok_line  = p->cur.line;
    int tok_col   = p->cur.col;
    p->cur.text   = NULL; /* transfer ownership */
    ep_next_token(p);

    /* Function call: STRING '(' [arglist] ')' */
    if (p->cur.type == TOK_LPAREN) {
      ep_next_token(p);
      Function fn = FindFunction(str);
      if (!fn) {
        char msg[256];
        snprintf(msg, sizeof(msg), "unknown function \"%s\"", str);
        ep_record_err(p, tok_line, tok_col, msg);
        free(str);
        p->depth--;
        return NULL;
      }

      int argc = 0, cap = 0;
      Expr ** argv = NULL;

      if (p->cur.type != TOK_RPAREN) {
        for (;;) {
          Expr * arg = ep_parse_or(p);
          if (!arg) {
            for (int i = 0; i < argc; ++i) FreeExpr(argv[i]);
            free(argv);
            free(str);
            p->depth--;
            return NULL;
          }
          if (argc >= cap) {
            int ncap = (cap == 0) ? 4 : (cap * 2);
            Expr ** na = (Expr **) realloc(argv, (size_t) ncap * sizeof(Expr *));
            if (!na) {
              FreeExpr(arg);
              for (int i = 0; i < argc; ++i) FreeExpr(argv[i]);
              free(argv);
              free(str);
              ep_record_err(p, tok_line, tok_col, "out of memory");
              p->depth--;
              return NULL;
            }
            argv = na;
            cap  = ncap;
          }
          argv[argc++] = arg;

          if (p->cur.type == TOK_COMMA) {
            ep_next_token(p);
            if (p->cur.type == TOK_RPAREN) {
              /* Tolerate optional trailing comma before ')' */
              break;
            }
            continue;
          }
          break;
        }
      }

      if (p->cur.type != TOK_RPAREN) {
        ep_record_err(p, p->cur.line, p->cur.col, "expected ',' or ')' in argument list");
        for (int i = 0; i < argc; ++i) FreeExpr(argv[i]);
        free(argv);
        free(str);
        p->depth--;
        return NULL;
      }
      int call_end = p->cur.end;
      ep_next_token(p);

      Expr * call = (Expr *) calloc(1, sizeof(Expr));
      if (!call) {
        for (int i = 0; i < argc; ++i) FreeExpr(argv[i]);
        free(argv);
        free(str);
        p->depth--;
        return NULL;
      }
      call->fn         = fn;
      call->name       = str;
      call->name_owned = 1;
      call->argc       = argc;
      call->argv       = argv;
      call->start      = start;
      call->end        = call_end;
      p->depth--;
      return call;
    }

    /* Plain string literal */
    Expr * lit = (Expr *) calloc(1, sizeof(Expr));
    if (!lit) {
      free(str);
      p->depth--;
      return NULL;
    }
    lit->fn         = Literal;
    lit->name       = str;
    lit->name_owned = 1;
    lit->argc       = 0;
    lit->argv       = NULL;
    lit->start      = start;
    lit->end        = end;
    p->depth--;
    return lit;
  }

  ep_record_err(p, p->cur.line, p->cur.col, "syntax error: unexpected token");
  p->depth--;
  return NULL;
}

static Expr * ep_parse_unary(edify_parser_t * p) {
  if (p->cur.type == TOK_BANG) {
    int start = p->cur.start;
    ep_next_token(p);
    Expr * sub = ep_parse_unary(p);
    if (!sub) return NULL;
    YYLTYPE loc = { start, sub->end };
    return Build(LogicalNotFn, loc, 1, sub);
  }
  return ep_parse_primary(p);
}

static Expr * ep_parse_concat(edify_parser_t * p) {
  Expr * left = ep_parse_unary(p);
  if (!left) return NULL;
  while (p->cur.type == TOK_PLUS) {
    ep_next_token(p);
    Expr * right = ep_parse_unary(p);
    if (!right) { FreeExpr(left); return NULL; }
    YYLTYPE loc = { left->start, right->end };
    left = Build(ConcatFn, loc, 2, left, right);
    if (!left) return NULL;
  }
  return left;
}

static Expr * ep_parse_eq(edify_parser_t * p) {
  Expr * left = ep_parse_concat(p);
  if (!left) return NULL;
  while (p->cur.type == TOK_EQ || p->cur.type == TOK_NE) {
    Function fn = (p->cur.type == TOK_EQ) ? EqualityFn : InequalityFn;
    ep_next_token(p);
    Expr * right = ep_parse_concat(p);
    if (!right) { FreeExpr(left); return NULL; }
    YYLTYPE loc = { left->start, right->end };
    left = Build(fn, loc, 2, left, right);
    if (!left) return NULL;
  }
  return left;
}

static Expr * ep_parse_and(edify_parser_t * p) {
  Expr * left = ep_parse_eq(p);
  if (!left) return NULL;
  while (p->cur.type == TOK_AND) {
    ep_next_token(p);
    Expr * right = ep_parse_eq(p);
    if (!right) { FreeExpr(left); return NULL; }
    YYLTYPE loc = { left->start, right->end };
    left = Build(LogicalAndFn, loc, 2, left, right);
    if (!left) return NULL;
  }
  return left;
}

static Expr * ep_parse_or(edify_parser_t * p) {
  Expr * left = ep_parse_and(p);
  if (!left) return NULL;
  while (p->cur.type == TOK_OR) {
    ep_next_token(p);
    Expr * right = ep_parse_and(p);
    if (!right) { FreeExpr(left); return NULL; }
    YYLTYPE loc = { left->start, right->end };
    left = Build(LogicalOrFn, loc, 2, left, right);
    if (!left) return NULL;
  }
  return left;
}

static Expr * ep_parse_sequence(edify_parser_t * p) {
  Expr * left = ep_parse_or(p);
  if (!left) return NULL;

  while (p->cur.type == TOK_SEMI) {
    while (p->cur.type == TOK_SEMI) {
      ep_next_token(p);
    }
    if (ep_can_end_sequence(p->cur.type)) {
      break;
    }
    Expr * right = ep_parse_or(p);
    if (!right) { FreeExpr(left); return NULL; }
    YYLTYPE loc = { left->start, right->end };
    left = Build(SequenceFn, loc, 2, left, right);
    if (!left) return NULL;
  }
  return left;
}

int yyparse(Expr ** root, int * error_count) {
  if (root) *root = NULL;
  if (error_count) *error_count = 0;

  g_errline   = -1;
  g_errcol    = -1;
  g_errmsg[0] = '\0';

  const char * src = g_pending_script ? g_pending_script : "";

  edify_parser_t p;
  memset(&p, 0, sizeof(p));
  p.src      = src;
  p.len      = strlen(src);
  p.pos      = 0;
  p.line     = 1;
  p.col      = 1;
  p.err_line = -1;
  p.err_col  = -1;

  ep_next_token(&p);
  Expr * tree = ep_parse_sequence(&p);

  if (tree && p.cur.type != TOK_EOF) {
    ep_record_err(&p, p.cur.line, p.cur.col, "unexpected trailing token");
    FreeExpr(tree);
    tree = NULL;
  }

  ep_tok_clear(&p.cur);

  g_errline = p.err_line;
  g_errcol  = p.err_col;
  snprintf(g_errmsg, sizeof(g_errmsg), "%s", p.err_msg);

  if (error_count) *error_count = p.error_count;
  if (p.error_count > 0 || !tree) {
    FreeExpr(tree);
    if (root) *root = NULL;
    return 1;
  }

  if (root) *root = tree;
  return 0;
}
