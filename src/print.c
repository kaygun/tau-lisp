/* Printer. readable=1 quotes strings so output can be read back. */
#include "tau_internal.h"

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

void print(V *x, FILE *f, int rd) {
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
}

/* Render a collection in its iteration order, without an intermediate list. */
V *join(V *values, int readable, const char *sep) {
  CollIter iter = coll_iter(values);
  V *first = coll_next(&iter);
  if (!first) return mkstr("");
  char *buf;
  size_t len;
  FILE *f = open_memstream(&buf, &len);
  print(first, f, readable);
  for (V *value; (value = coll_next(&iter));) {
    fputs(sep, f);
    print(value, f, readable);
  }
  fclose(f);
  return take_str(buf);
}
const char *text(V *x, int readable) { return join(cons(x, NIL), readable, "")->str; }
const char *vstr(V *x) { return text(x, 1); }
