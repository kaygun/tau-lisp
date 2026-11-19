/* Driver: REPL, file runner, load, and the core library (lib/core.tl). */
#include "tau.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *script_dir; /* directory of the script given on the command line */

static void report(V *err) { /* an uncaught error reaching the top level */
  fprintf(stderr, "error: %s\n", err->t == T_STR ? err->str : vstr(err));
}

static int run(FILE *f, int interactive) {
  Rd r = {f, 1};
  volatile int ok = 1;
  for (;;) {
    jmp_buf jb, *saved = errjmp;
    errjmp = &jb;
    if (setjmp(jb)) {
      report(errval);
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

/* 1 if the file ran without errors, 0 if one stopped it, -1 if it can't be opened */
static int run_file(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return -1;
  int ok = run(f, 0);
  fclose(f);
  return ok;
}

PRIM(p_load) {
  V *p = arg(&a, "load");
  if (p->t != T_STR) die("load: expected a path string");
  int ok = run_file(p->str);
  if (ok < 0) die("load: cannot open %s", p->str);
  if (!ok) die("load: %s failed", p->str);
  return TRUE;
}

/* ---------- primitives for modules (import itself is in lib/core.tl) ---------- */
static V *read_forms(FILE *f) {
  Rd r = {f, 1};
  V *forms = NIL, **t = &forms;
  for (V *x; (x = read1(&r)) != eof_marker;) t = push(t, x);
  fclose(f);
  return forms;
}
PRIM(p_read_file) { /* (read-file "path") : every form in the file, as a list */
  V *p = arg(&a, "read-file");
  if (p->t != T_STR) die("read-file: expected a path string");
  FILE *f = fopen(p->str, "r");
  if (!f) die("read-file: cannot open %s", p->str);
  return read_forms(f);
}

/* lib/NAME.tl files other than core.tl, compiled in by the Makefile as {name, source} */
static const struct { const char *name, *src; } builtin_modules[] = {
#include "stdlib.inc"
    {NULL, NULL}};
PRIM(p_builtin_module) { /* (%builtin-module "io") : the module's forms, or nil */
  V *m = arg(&a, "%builtin-module");
  for (int i = 0; builtin_modules[i].name; i++)
    if (!strcmp(builtin_modules[i].name, m->str))
      return read_forms(fmemopen((void *)builtin_modules[i].src, strlen(builtin_modules[i].src), "r"));
  return NIL;
}
PRIM(p_eval) { return eval(arg(&a, "eval"), NIL); } /* (eval form), at top level */
PRIM(p_globals) { return global_names(); }
PRIM(p_symbol) {
  V *s = arg(&a, "symbol");
  if (s->t != T_STR) die("symbol: expected a string");
  return intern(s->str);
}
/* (%find-module "geo.shapes") : the path of geo/shapes.tl in the script's
 * directory, the current directory, or a directory on $TAU_PATH; or nil */
PRIM(p_find_module) {
  V *m = arg(&a, "%find-module");
  char rel[256], path[1024];
  snprintf(rel, sizeof rel, "%s.tl", m->str);
  for (char *c = rel; *c && strcmp(c, ".tl"); c++) if (*c == '.') *c = '/';
  const char *tau_path = getenv("TAU_PATH");
  char *dirs = GC_STRDUP(tau_path ? tau_path : ""), *save = NULL;
  const char *fixed[] = {script_dir ? script_dir : ".", "."};
  for (int i = 0;; i++) {
    const char *dir = i < 2 ? fixed[i] : strtok_r(i == 2 ? dirs : NULL, ":", &save);
    if (!dir) return NIL;
    snprintf(path, sizeof path, "%s/%s", dir, rel);
    if (access(path, R_OK) == 0) return str(GC_STRDUP(path));
  }
}

/* lib/core.tl, turned into a C string literal by the Makefile */
static const char core[] =
#include "core.inc"
    ;

int main(int argc, char **argv) {
  GC_INIT();
  GC_expand_hp(64 << 20); /* start big: avoids constant heap growth/unmapping */
  eof_marker = mk(T_NIL);
  init_symbols();
  init_prim_num();
  init_prim_coll();
  init_prim_misc();
  init_prim_io();
  init_prim_str();
  defprim("load", p_load); defprim("read-file", p_read_file); defprim("eval", p_eval);
  defprim("symbol", p_symbol); defprim("%find-module", p_find_module);
  defprim("%builtin-module", p_builtin_module); defprim("%globals", p_globals);

  /* Load the core library, then rebase it as the module `core` (see the end of
   * lib/core.tl), so redefining a core name in user code can't break it. */
  FILE *pf = fmemopen((void *)core, sizeof core - 1, "r");
  if (!run(pf, 0)) return 1;
  fclose(pf);
  pf = fmemopen((void *)core, sizeof core - 1, "r");
  intern("%core-forms")->sym.gval = read_forms(pf);
  FILE *rebase = fmemopen("(%rebase-core)", 14, "r");
  if (!run(rebase, 0)) return 1;
  fclose(rebase);

  if (argc == 1) return run(stdin, isatty(0)) ? 0 : 1;
  script_dir = GC_STRDUP(argv[1]);
  char *slash = strrchr(script_dir, '/');
  if (slash) *slash = 0; else script_dir = ".";
  for (int i = 1; i < argc; i++) {
    int ok = run_file(argv[i]);
    if (ok < 0) fprintf(stderr, "cannot open %s\n", argv[i]);
    if (ok <= 0) return 1;
  }
  return 0;
}
