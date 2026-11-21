/* Reader: lists, dotted pairs, [vectors], #{sets}, {maps}, quote family,
 * strings, ints, floats, nil/t, symbols and :keywords. ';' comments. */
#include "tau.h"

#include <errno.h>

#include <ctype.h>
#include <stdlib.h>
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
      ch = ch == 'n' ? '\n' : ch == 't' ? '\t' : ch;
    }
    if (n + 2 > cap) { char *nb = GC_MALLOC_ATOMIC(cap *= 2); memcpy(nb, b, n); b = nb; }
    b[n++] = (char)ch;
  }
  b[n] = 0;
  return str(b);
}

/* A token is numeric when it starts with a digit, or a sign/dot then digit. */
static int numeric(const char *s) {
  if (*s == '+' || *s == '-') s++;
  if (*s == '.') s++;
  return isdigit((unsigned char)*s);
}

static V *atom(const char *buf) {
  if (numeric(buf)) {
    char *end;
    errno = 0;
    long i = strtol(buf, &end, 10);
    if (*end == 0 && errno != ERANGE) return num(i);
    if (*end == 0) { /* an integer literal too large for a long */
      mpz_t z;
      mpz_init_set_str(z, buf + (*buf == '+'), 10);
      return big(z);
    }
    double d = strtod(buf, &end);
    if (*end == 0) return flt(d);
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
  int n = c->t == T_MAP ? 2 * c->vec.n : c->vec.n;
  c->lit = 1;
  for (int i = 0; i < n && c->lit; i++) c->lit = constant(e[i]);
  return c;
}

V *read1(Rd *r) {
  int c = skipws(r);
  if (c == EOF) return eof_marker;
  getc(r->f);
  switch (c) {
  case '(': return readseq(r, ')', 1);
  case '[': return literal(from_list(T_VEC, readseq(r, ']', 0)));
  case '{': return literal(map_from_flat(readseq(r, '}', 0)));
  case '#':
    if (getc(r->f) == '{') return literal(from_list(T_SET, readseq(r, '}', 0)));
    die("unknown dispatch after '#' on line %d", r->line);
  case ')': case ']': case '}': die("unexpected '%c' on line %d", c, r->line);
  case '\'': return list2(S_quote, read1(r));
  case '`': return list2(S_qq, read1(r));
  case ',':
    if (peekc(r) == '@') { getc(r->f); return list2(S_unqs, read1(r)); }
    return list2(S_unq, read1(r));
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
