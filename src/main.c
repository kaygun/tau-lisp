/* Driver: the REPL and the script runner, built on embed.c. */
#include "tau.h"
#include "tau_embed.h"

#include <string.h>
#include <unistd.h>

/* The REPL: an error is reported and the next form is read. */
static void repl(FILE *f, int interactive) {
  Rd r = {f, 1};
  for (;;) {
    jmp_buf jb, *saved = errjmp;
    errjmp = &jb;
    if (setjmp(jb)) {
      fprintf(stderr, "error: %s\n", errval->t == T_STR ? errval->str : vstr(errval));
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
}

int main(int argc, char **argv) {
  /* args: the command-line arguments after the script, as strings */
  V *args = NIL, **t = &args;
  for (int i = 2; i < argc; i++) t = push(t, str(argv[i]));
  if (!tau_start(args)) {
    fprintf(stderr, "error: %s\n", tau_last_error());
    return 1;
  }
  if (argc == 1) {
    repl(stdin, isatty(0));
    return 0;
  }
  char *dir = GC_STRDUP(argv[1]), *slash = strrchr(dir, '/');
  if (slash) *slash = 0;
  tau_set_module_dir(slash ? dir : ".");
  FILE *f = fopen(argv[1], "r"); /* ./tau script.tl arg ... */
  if (!f) {
    fprintf(stderr, "cannot open %s\n", argv[1]);
    return 1;
  }
  int ok = tau_run_stream(f, NULL);
  fclose(f);
  if (!ok) fprintf(stderr, "error: %s\n", tau_last_error());
  return ok ? 0 : 1;
}
