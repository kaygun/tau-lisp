/* Driver: REPL, file runner, load, and the Lisp-level prelude. */
#include "tau.h"

#include <unistd.h>

static int run(FILE *f, int interactive) {
  Rd r = {f, 1};
  volatile int ok = 1;
  for (;;) {
    jmp_buf jb, *saved = errjmp;
    errjmp = &jb;
    if (setjmp(jb)) {
      ok = 0;
      if (!interactive) { errjmp = saved; return 0; }
      int c;
      while ((c = getc(f)) != '\n' && c != EOF) {}
      continue;
    }
    if (interactive) { fputs("τ> ", stdout); fflush(stdout); }
    V *x = read1(&r);
    if (x == eof_marker) { errjmp = saved; break; }
    V *v = eval(x, NIL);
    if (v->t == T_RECUR) die("recur used outside a function or loop");
    if (interactive) { print(v, stdout, 1); putchar('\n'); }
    errjmp = saved;
  }
  if (interactive) putchar('\n');
  return ok;
}

PRIM(p_load) {
  V *p = arg(&a, "load");
  if (p->t != T_STR) die("load: expected a path string");
  FILE *f = fopen(p->str, "r");
  if (!f) die("load: cannot open %s", p->str);
  int ok = run(f, 0);
  fclose(f);
  if (!ok) die("load: %s failed", p->str);
  return TRUE;
}

static const char prelude[] =
  "(def defmacro (macro defmacro (name params & body)"
  "  `(def ,name (macro ,name ,params ,@body))))"
  "(defmacro defun (name params & body)"
  "  `(def ,name (lambda ,name ,params ,@body)))";

int main(int argc, char **argv) {
  GC_INIT();
  GC_expand_hp(64 << 20); /* start big: avoids constant heap growth/unmapping */
  eof_marker = mk(T_NIL);
  init_symbols();
  init_prim_num();
  init_prim_coll();
  init_prim_misc();
  defprim("load", p_load);

  FILE *pf = fmemopen((void *)prelude, sizeof prelude - 1, "r");
  if (!run(pf, 0)) return 1;
  fclose(pf);

  if (argc > 1) {
    for (int i = 1; i < argc; i++) {
      FILE *f = fopen(argv[i], "r");
      if (!f) { fprintf(stderr, "cannot open %s\n", argv[i]); return 1; }
      int ok = run(f, 0);
      fclose(f);
      if (!ok) return 1;
    }
    return 0;
  }
  return run(stdin, isatty(0)) ? 0 : 1;
}
