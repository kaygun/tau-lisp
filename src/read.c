/* Reader: lists, dotted pairs, [vectors], #{sets}, {maps}, quote family,
 * strings, ints, floats, nil/t, symbols and :keywords. ';' comments. */
#include "tau_internal.h"

#include <ctype.h>
#include <errno.h>
#include <string.h>

V *eof_marker;

static int peekc(Rd *r) { int c = getc(r->f); ungetc(c, r->f); return c; }

static int skipws(Rd *r) {
  for (;;) {
    int c = getc(r->f);
    if (c == ';') while (c != '\n' && c != EOF) c = getc(r->f);
    if (c == EOF) return EOF;
    if (c == '\n') r->line++;
    if (c > ' ') { ungetc(c, r->f); return c; }
  }
}

static int delim(int c) { return c == EOF || c <= ' ' || strchr("()[]{}\";'`,", c); }

static V *readseq(Rd *r, int close, int dotted) {
  V *head = NIL, **tail = &head;
  for (;;) {
    int c = skipws(r);
    if (c == EOF) die("unexpected end of input");
    if (c == close) { getc(r->f); return head; }
    if (strchr(")]}", c)) die("mismatched '%c' on line %d", c, r->line);
    V *x = read1(r);
    if (dotted && x->t == T_SYM && !strcmp(x->sym.name, ".")) {
      if (head == NIL) die("bad dotted list on line %d", r->line); /* (. x) */
      *tail = read1(r);
      if (skipws(r) != close) die("bad dotted list on line %d", r->line);
      getc(r->f);
      return head;
    }
    tail = push(tail, x);
  }
}

static V *readstr(Rd *r) {
  size_t n = 0, cap = 16;
  char *b = GC_MALLOC_ATOMIC(cap);
  for (;;) {
    int ch = getc(r->f);
    if (ch == EOF) die("unterminated string");
    if (ch == '"') break;
    if (ch == '\n') r->line++;
    if (ch == '\\') {
      ch = getc(r->f);
      if (ch == EOF) die("unterminated string");
      if (ch == '\n') r->line++;
      ch = ch == 'n' ? '\n' : ch == 't' ? '\t' : ch;
    }
    if (n + 2 > cap) { char *nb = GC_MALLOC_ATOMIC(cap *= 2); memcpy(nb, b, n); b = nb; }
    b[n++] = (char)ch;
  }
  b[n] = 0;
  return mkstr(b);
}

/* A token is numeric when it starts with a digit, or a sign/dot then digit. */
static int numeric(const char *s) {
  if (*s == '+' || *s == '-') s++;
  if (*s == '.') s++;
  return isdigit((unsigned char)*s);
}

static V *atom(const char *buf) {
  if (numeric(buf)) {
    V *v = parse_number(buf);
    if (v) return v;
    die("malformed number: %s", buf);
  }
  if (!strcmp(buf, "nil")) return NIL;
  if (!strcmp(buf, "t") || !strcmp(buf, "true")) return TRUE;
  return intern(buf);
}

/* Mark a collection literal whose elements are all constants (numbers,
 * strings, keywords, nil, t, or such literals): evaluating it returns it. */
static int constant(V *x) {
  return isnum(x) || x->t == T_STR || x->t == T_NIL ||
         x->t == T_TRUE || iskw(x) || x->lit;
}
static V *literal(V *c) {
  V **e = entries(c);
  size_t n = entry_slots(c);
  c->lit = 1;
  for (size_t i = 0; i < n && c->lit; i++) c->lit = constant(e[i]);
  return c;
}

static V *map_from_flat(V *kvs) {
  V *m = coll(T_MAP, 0);
  for (; iscons(kvs); kvs = cdr(cdr(kvs))) {
    if (!iscons(cdr(kvs))) die("a map needs an even number of keys and values");
    m = map_put(m, car(kvs), car(cdr(kvs)));
  }
  return m;
}

static V *read_required(Rd *r) {
  V *x = read1(r);
  if (x == eof_marker) die("unexpected end of input");
  return x;
}

static V *read1_inner(Rd *r, int c) {
  switch (c) {
  case '(': return readseq(r, ')', 1);
  case '[': return literal(from_list(T_VEC, readseq(r, ']', 0)));
  case '{': return literal(map_from_flat(readseq(r, '}', 0)));
  case '#':
    if (getc(r->f) == '{') return literal(from_list(T_SET, readseq(r, '}', 0)));
    die("unknown dispatch after '#' on line %d", r->line);
  case ')': case ']': case '}': die("unexpected '%c' on line %d", c, r->line);
  case '\'': return list2(S_quote, read_required(r));
  case '`': return list2(S_qq, read_required(r));
  case ',':
    if (peekc(r) == '@') { getc(r->f); return list2(S_unqs, read_required(r)); }
    return list2(S_unq, read_required(r));
  case '"': return readstr(r);
  }
  char buf[256];
  int n = 0;
  buf[n++] = (char)c;
  while (!delim(peekc(r))) {
    if (n == 255) die("token too long on line %d", r->line);
    buf[n++] = (char)getc(r->f);
  }
  buf[n] = 0;
  return atom(buf);
}

V *read1(Rd *r) {
  int c = skipws(r);
  if (c == EOF) {
    if (ferror(r->f)) die("cannot read source: %s", strerror(errno));
    return eof_marker;
  }
  if (r->depth >= TAU_MAX_READ_DEPTH) die("maximum nesting depth exceeded on line %d", r->line);
  getc(r->f);
  r->depth++;
  V *res = read1_inner(r, c);
  r->depth--;
  return res;
}

/* fmemopen(..., 0, "r") is non-portable (returns NULL on some platforms), so
 * callers handle empty strings before calling open_source(). */
FILE *open_source(const char *src) {
  size_t len = strlen(src);
  if (len == 0) return NULL;
  return fmemopen((void *)src, len, "r");
}

typedef struct { Rd reader; int collect; } ReadSource;

static V *read_forms(void *ctx) {
  ReadSource *source = ctx;
  V *forms = NIL, **t = &forms;
  for (V *x; (x = read1(&source->reader)) != eof_marker;)
    if (source->collect) t = push(t, x);
  return forms;
}

static int read_source(FILE *f, V **result, int *error_line) {
  ReadSource source = {{f, 1, 0}, !error_line};
  int ok = protect(read_forms, &source, result);
  fclose(f);
  if (error_line) *error_line = source.reader.line - 1;
  return ok;
}

/* Every form in f, or 0 with errval set on a syntax error; f is closed. */
int read_all_forms(FILE *f, V **forms) {
  return read_source(f, forms, NULL);
}

V *source_diagnostic(const char *source) {
  if (!*source) return NIL;
  FILE *f = open_source(source);
  if (!f) die("%syntax-error: cannot open source");
  V *ignored;
  int line;
  if (read_source(f, &ignored, &line)) return NIL;
  return vec2(num(line), errval);
}
