/* Driver: REPL, file runner, module primitives, and the core library (lib/core.tl). */
#include "tau.h"

#include <signal.h>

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


/* ---------- primitives for modules (import itself is in lib/core.tl) ---------- */
static V *read_forms(FILE *f) {
  Rd r = {f, 1};
  V *forms = NIL, **t = &forms;
  for (V *x; (x = read1(&r)) != eof_marker;) t = push(t, x);
  fclose(f);
  return forms;
}
PRIM(p_read_file) { /* (read-file "path") : every form in the file, as a list */
  const char *path = sarg(&a, "read-file");
  FILE *f = fopen(path, "r");
  if (!f) die("read-file: cannot open %s", path);
  return read_forms(f);
}

/* lib/NAME.tl files other than core.tl, compiled in by the Makefile as {name, source} */
static const struct { const char *name, *src; } builtin_modules[] = {
#include "stdlib.inc"
    {NULL, NULL}};
PRIM(p_builtin_module) { /* (%builtin-module "io") : the module's forms, or nil */
  const char *m = sarg(&a, "%builtin-module");
  for (int i = 0; builtin_modules[i].name; i++)
    if (!strcmp(builtin_modules[i].name, m))
      return read_forms(fmemopen((void *)builtin_modules[i].src, strlen(builtin_modules[i].src), "r"));
  return NIL;
}
PRIM(p_eval) { return eval_copy(arg(&a, "eval")); } /* (eval form), at top level */
PRIM(p_globals) { return global_names(); }
PRIM(p_symbol) { return intern(sarg(&a, "symbol")); }
/* (%find-module "geo.shapes") : the path of geo/shapes.tl in the script's
 * directory, the current directory, or a directory on $TAU_PATH; or nil */
PRIM(p_find_module) {
  char rel[256], path[1024];
  snprintf(rel, sizeof rel, "%s.tl", sarg(&a, "%find-module"));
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

static void *gmp_alloc(size_t n) { return GC_MALLOC_ATOMIC(n); }
static void *gmp_realloc(void *p, size_t old, size_t n) { (void)old; return GC_REALLOC(p, n); }
static void gmp_free(void *p, size_t n) { (void)p; (void)n; }

int main(int argc, char **argv) {
  GC_INIT();
  /* a write to a process that has exited fails with EPIPE instead of killing
   * the interpreter; spawn restores the default for the commands it runs */
  signal(SIGPIPE, SIG_IGN);
  /* GMP allocates its limbs from the GC, which frees them with their values */
  mp_set_memory_functions(gmp_alloc, gmp_realloc, gmp_free);
  GC_expand_hp(64 << 20); /* start big: avoids constant heap growth/unmapping */
  eof_marker = mk(T_NIL);
  init_symbols();
  init_prim_num();
  init_prim_coll();
  init_prim_misc();
  init_prim_io();
  init_prim_str();
  init_prim_system();
  defprim("read-file", p_read_file); defprim("eval", p_eval);
  defprim("symbol", p_symbol); defprim("%find-module", p_find_module);
  defprim("%builtin-module", p_builtin_module); defprim("%globals", p_globals);

  /* args: the command-line arguments after the script, as strings. Defined
   * before the core library, so it is a core name (core/args) like the rest. */
  V *args = NIL, **t = &args;
  for (int i = 2; i < argc; i++) t = push(t, str(argv[i]));
  intern("args")->sym.gval = args;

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
  int ok = run_file(argv[1]); /* ./tau script.tl arg ... */
  if (ok < 0) fprintf(stderr, "cannot open %s\n", argv[1]);
  return ok > 0 ? 0 : 1;
}
