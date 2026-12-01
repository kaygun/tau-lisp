/* Printer. readable=1 quotes strings so output can be read back. */
#include "tau_internal.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void printseq(V *c, FILE *f, const char *open, const char *close, int rd) {
  fputs(open, f);
  size_t n = entry_slots(c);
  V **e = entries(c);
  for (size_t i = 0; i < n; i++) { if (i) fputc(' ', f); print(e[i], f, rd); }
  fputs(close, f);
}

static void printflt(double d, FILE *f) {
  if (isnan(d)) { fputs("nan", f); return; } /* printf may add a sign */
  char b[64];
  for (int prec = 15; prec <= 17; prec++) { /* shortest text that reads back exactly */
    snprintf(b, sizeof b, "%.*g", prec, d);
    if (strtod(b, NULL) == d) break;
  }
  if (!strpbrk(b, ".eni")) strcat(b, ".0"); /* keep 2.0 distinct from 2 */
  fputs(b, f);
}

static void printstr(const char *s, FILE *f) {
  fputc('"', f);
  for (; *s; s++) {
    if (*s == '\n') { fputs("\\n", f); continue; }
    if (*s == '\t') { fputs("\\t", f); continue; }
    if (*s == '"' || *s == '\\') fputc('\\', f);
    fputc(*s, f);
  }
  fputc('"', f);
}

/* Set when print reaches the depth limit. It then prints nothing more, and
 * close_buffer reports it: raising here would leak the stream. */
static int too_deep;

void print(V *x, FILE *f, int rd) {
  int nested = iscoll(x);
  if (nested && value_depth >= TAU_MAX_VALUE_DEPTH) too_deep = 1;
  if (too_deep) return;
  value_depth += nested;
  switch (x->t) {
  case T_NIL: fputs("nil", f); break;
  case T_TRUE: fputs("t", f); break;
  case T_INT: fprintf(f, "%ld", x->i); break;
  case T_BIG: mpz_out_str(f, 10, x->z); break;
  case T_FLT: printflt(x->d, f); break;
  case T_SYM: fputs(x->sym.name, f); break;
  case T_STR: if (rd) printstr(x->str, f); else fputs(x->str, f); break;
  case T_CONS:
    if (car(x) == S_quote && iscons(cdr(x)) && cdr(cdr(x)) == NIL) {
      fputc('\'', f);
      print(car(cdr(x)), f, rd);
      break;
    }
    fputc('(', f);
    for (;;) {
      print(car(x), f, rd);
      x = cdr(x);
      if (!iscons(x)) break;
      fputc(' ', f);
    }
    if (x != NIL) { fputs(" . ", f); print(x, f, rd); }
    fputc(')', f);
    break;
  case T_VEC: printseq(x, f, "[", "]", rd); break;
  case T_SET: printseq(x, f, "#{", "}", rd); break;
  case T_MAP: printseq(x, f, "{", "}", rd); break;
  case T_FN: case T_MAC: fprintf(f, "#<%s %s>", tname(x), name_of(x->fn.name)); break;
  case T_PRIM: fprintf(f, "#<fn %s>", x->prim.name); break;
  case T_RECUR: fputs("#<recur>", f); break;
  case T_STREAM:
    fprintf(f, "#<%s %s%s>", x->io.binary ? "binary-stream" : "stream", x->io.name, x->io.f ? "" : " closed");
    break;
  case T_USERDATA:
    if (x->ud.tag) fprintf(f, "#<userdata %s>", x->ud.tag);
    else fputs("#<userdata>", f);
    break;
  }
  value_depth -= nested;
}

void check_stream(V *s, const char *who, int binary) {
  if (!s->io.f) die("%s: stream %s is closed", who, s->io.name);
  if (binary >= 0 && s->io.binary != binary)
    die("%s: %s is a %s stream; use %s", who, s->io.name, s->io.binary ? "binary" : "text",
        s->io.binary ? "read and write-bytes" : "read-line, read-lines, read-all and write");
}
_Noreturn void stream_error(V *s, const char *who, int err) {
  die("%s: %s: %s", who, s->io.name, strerror(err));
}
void write_text(V *s, const char *str, const char *who) {
  check_stream(s, who, 0);
  if (fputs(str, s->io.f) < 0) stream_error(s, who, errno);
}

FILE *open_buffer(char **buf, size_t *len) {
  FILE *f = open_memstream(buf, len);
  if (!f) die("cannot open a memory stream");
  too_deep = 0;
  return f;
}

V *close_buffer(FILE *f, char **buf) {
  fclose(f);
  if (!too_deep) return take_str(*buf);
  free(*buf);
  return NULL;
}

/* Render a collection in its iteration order, without an intermediate list. */
static V *join_items(V *values, int readable, const char *sep) {
  CollIter items = coll_iter(values);
  V *value = coll_next(&items);
  if (!value) return mkstr("");
  char *buf;
  size_t len;
  FILE *f = open_buffer(&buf, &len);
  print(value, f, readable);
  while ((value = coll_next(&items))) {
    fputs(sep, f);
    print(value, f, readable);
  }
  return close_buffer(f, &buf);
}
V *join(V *values, int readable, const char *sep) {
  V *s = join_items(values, readable, sep);
  if (!s) die(TOO_DEEP);
  return s;
}
const char *text(V *x, int readable) {
  V *s = join_items(cons(x, NIL), readable, "");
  return s ? s->str : NULL;
}
const char *vstr(V *x) {
  const char *s = text(x, 1);
  return s ? s : "#<value nested too deeply>";
}
