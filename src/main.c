/* Driver: prompt and output policy around the public embedding API. */
#include "tau.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct { int interactive; } ReplCtx;
static void repl_result(tau_val *value, const char *error, void *ctx) {
  ReplCtx *repl = ctx;
  if (error) fprintf(stderr, "error: %s\n", error);
  else if (repl->interactive) printf("%s\n", tau_to_text(value, true));
  if (repl->interactive) { fputs("τ> ", stdout); fflush(stdout); }
}
static void repl(FILE *f, int interactive) {
  ReplCtx ctx = {interactive};
  if (interactive) { fputs("τ> ", stdout); fflush(stdout); }
  tau_eval_stream(f, repl_result, &ctx);
  if (interactive) putchar('\n');
}

int main(int argc, char **argv) {
  /* args: the command-line arguments after the script, as strings */
  const char *const *args = argc > 2 ? (const char *const *)(argv + 2) : NULL;
  size_t nargs = argc > 2 ? (size_t)(argc - 2) : 0;
  if (!tau_init_args(args, nargs)) {
    fprintf(stderr, "error: %s\n", tau_last_error());
    return 1;
  }
  if (argc == 1) {
    repl(stdin, isatty(0));
    return 0;
  }
  if (argc == 2 && strcmp(argv[1], "--lsp") == 0) {
    tau_val *result = tau_eval_string("(import lsp) (lsp/serve)");
    if (!result) {
      fprintf(stderr, "error: %s\n", tau_last_error());
      return 1;
    }
    return tau_is_nil(result) ? 0 : 1;
  }
  char *dir = strdup(argv[1]);
  if (!dir) {
    fprintf(stderr, "cannot allocate script path\n");
    return 1;
  }
  char *slash = strrchr(dir, '/');
  if (slash) *slash = 0;
  tau_set_module_dir(slash ? dir : ".");
  free(dir);
  if (!tau_load_file(argv[1])) {
    fprintf(stderr, "error: %s\n", tau_last_error());
    return 1;
  }
  return 0;
}
