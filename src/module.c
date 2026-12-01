/* Built-in sources and filesystem search for the Tau import machinery. */
#include "tau_internal.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *module_dir = ".";

void module_set_dir(const char *dir, int copy) {
  if (!dir) dir = ".";
  module_dir = copy ? GC_STRDUP(dir) : dir;
}

/* every form in f, which is closed; a syntax error is raised */
static V *forms_of(FILE *f) {
  V *forms;
  if (!read_all_forms(f, &forms)) raise_value(errval);
  return forms;
}

/* ---------- primitives for modules (import itself is in lib/core.tl) ---------- */
PRIM(p_read_file) { /* (read-file "path") : every form in the file, as a list */
  const char *path = sarg(&a, "read-file");
  FILE *f = fopen(path, "r");
  if (!f) die("read-file: cannot open %s", path);
  return forms_of(f);
}
PRIM(p_syntax_error) { return source_diagnostic(sarg(&a, "%syntax-error")); }

/* lib/NAME.tl files other than core.tl, compiled in by the Makefile as {name, source} */
static const struct { const char *name, *src; } builtin_modules[] = {
#include "stdlib.inc"
    {NULL, NULL}};
PRIM(p_builtin_module) { /* (%builtin-module "io") : the module's forms, or nil */
  const char *m = sarg(&a, "%builtin-module");
  for (int i = 0; builtin_modules[i].name; i++) {
    if (strcmp(builtin_modules[i].name, m)) continue;
    FILE *input = open_source(builtin_modules[i].src); /* NULL for an empty source */
    return input ? forms_of(input) : NIL;
  }
  return NIL;
}
PRIM(p_eval) { return eval_copy(arg(&a, "eval")); } /* (eval form), at top level */
PRIM(p_globals) { return global_names(); }
PRIM(p_symbol) { return intern(sarg(&a, "symbol")); }
/* (%find-module "geo.shapes") : the path of geo/shapes.tl in the module
 * directory, the current directory, or a directory on $TAU_PATH; or nil */
PRIM(p_find_module) {
  char rel[256], path[1024];
  snprintf(rel, sizeof rel, "%s.tl", sarg(&a, "%find-module"));
  for (char *c = rel; *c && strcmp(c, ".tl"); c++) if (*c == '.') *c = '/';
  const char *tau_path = getenv("TAU_PATH");
  char *dirs = GC_STRDUP(tau_path ? tau_path : ""), *save = NULL;
  const char *fixed[] = {module_dir, "."};
  for (int i = 0;; i++) {
    const char *dir = i < 2 ? fixed[i] : strtok_r(i == 2 ? dirs : NULL, ":", &save);
    if (!dir) return NIL;
    snprintf(path, sizeof path, "%s/%s", dir, rel);
    if (access(path, R_OK) == 0) return mkstr(GC_STRDUP(path));
  }
}

void init_modules(void) {
  defprim("read-file", p_read_file); defprim("eval", p_eval);
  defprim("%syntax-error", p_syntax_error);
  defprim("symbol", p_symbol); defprim("%find-module", p_find_module);
  defprim("%builtin-module", p_builtin_module); defprim("%globals", p_globals);
}
