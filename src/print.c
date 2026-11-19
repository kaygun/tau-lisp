/* Printer. readable=1 quotes strings so output can be read back. */
#include "tau.h"

#include <stdlib.h>
#include <string.h>

static void printseq(V *c, FILE *f, const char *open, const char *close, int rd) {
  fputs(open, f);
  int n = c->t == T_MAP ? 2 * c->vec.n : c->vec.n;
  V **e = entries(c);
  for (int i = 0; i < n; i++) { if (i) fputc(' ', f); print(e[i], f, rd); }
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
  case T_FN: case T_MAC:
    fprintf(f, x->t == T_FN ? "#<fn %s>" : "#<macro %s>",
            x->fn.name != NIL ? x->fn.name->sym.name : "anon");
    break;
  case T_PRIM: fprintf(f, "#<prim %s>", x->prim.name); break;
  case T_CLO:
    fprintf(f, "#<closure %s {", x->clo.name != NIL ? x->clo.name->sym.name : "anon");
    for (V *e = x->clo.env; e != NIL; e = cdr(e)) {
      print(car(car(e)), f, rd);
      fputc(' ', f);
      print(cdr(car(e)), f, rd);
      if (cdr(e) != NIL) fputc(' ', f);
    }
    fputs("}>", f);
    break;
  case T_RECUR: fputs("#<recur>", f); break;
  }
}

/* print elements of a list into a fresh string, separated by sep */
char *join(V *list, int readable, const char *sep) {
  char *buf;
  size_t len;
  FILE *f = open_memstream(&buf, &len);
  for (V *l = list; iscons(l); l = cdr(l)) {
    if (l != list) fputs(sep, f);
    print(car(l), f, readable);
  }
  fclose(f);
  char *s = GC_STRDUP(buf);
  free(buf);
  return s;
}
char *vstr(V *x) { return join(cons(x, NIL), 1, ""); }
