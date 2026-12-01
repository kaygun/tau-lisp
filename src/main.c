/* Driver: prompt and output policy around the public embedding API. */
#include "tau.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void prompt(void) { fputs("τ> ", stdout); fflush(stdout); }
static void repl_result(tau_val *value, const char *error, void *ctx) {
  int interactive = *(int *)ctx;
  const char *text = NULL;
  if (!error && interactive && !(text = tau_to_text(value, true))) error = tau_last_error();
  if (error) fprintf(stderr, "error: %s\n", error);
  else if (text) printf("%s\n", text);
  if (interactive) prompt();
}
static void repl(FILE *f, int interactive) {
  if (interactive) prompt();
  tau_eval_stream(f, repl_result, &interactive);
  if (interactive) putchar('\n');
}

int main(int argc, char **argv) {
  /* args: the command-line arguments after the script, as strings */
  const char *const *args = argc > 2 ? (const char *const *)(argv + 2) : NULL;
  size_t nargs = argc > 2 ? (size_t)(argc - 2) : 0;
  if (!tau_init_args(args, nargs)) goto error;
  if (argc == 1) {
    repl(stdin, isatty(0));
    return 0;
  }
  if (argc == 2 && strcmp(argv[1], "--lsp") == 0) {
    tau_val *result = tau_eval_string("(import lsp) (lsp/serve)");
    if (!result) goto error;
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
  if (tau_load_file(argv[1])) return 0;
error:
  fprintf(stderr, "error: %s\n", tau_last_error());
  return 1;
}
