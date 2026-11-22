/* Embedding: interpreter startup, the module primitives, and the public API
 * of tau_embed.h. The REPL and script runner in main.c are built on it. */
#include "tau.h"
#include "tau_embed.h"

#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *module_dir = "."; /* searched first by import */
static char last_error[512];

static void set_error(V *err) {
  snprintf(last_error, sizeof last_error, "%s", err->t == T_STR ? err->str : vstr(err));
}

/* ---------- reading and running forms ---------- */
static FILE *open_string(const char *src) { return fmemopen((void *)src, strlen(src), "r"); }

static V *read_forms(FILE *f) {
  Rd r = {f, 1};
  V *forms = NIL, **t = &forms;
  for (V *x; (x = read1(&r)) != eof_marker;) t = push(t, x);
  return forms;
}

/* Every form in f, or 0 with errval set on a syntax error; f is closed. */
static V *read_forms_c(void *f) { return read_forms(f); }
static int read_all(FILE *f, V **forms) {
  int ok = protect(read_forms_c, f, forms);
  fclose(f);
  return ok;
}

/* One reader/evaluator step shared by whole-stream and recoverable REPL APIs. */
typedef struct { Rd *reader; V *value; } EvalNextCtx;
static V *eval_next(void *ctx) {
  EvalNextCtx *x = ctx;
  V *form = read1(x->reader);
  if (form == eof_marker) return eof_marker;
  x->value = eval(form, NIL);
  if (x->value->t == T_RECUR) die("recur used outside a function or loop");
  return x->value;
}

/* Reads and evaluates all forms (including later forms after macro defs). */
typedef struct { Rd reader; V *last; } RunCtx;
static V *run_forms(void *vctx) {
  RunCtx *x = vctx;
  EvalNextCtx next = {&x->reader, NIL};
  for (;;) {
    if (eval_next(&next) == eof_marker) return x->last;
    x->last = next.value;
  }
}
static int run_stream(FILE *f, V **result) {
  RunCtx x = {{f, 1}, NIL};
  V *r;
  int ok = protect(run_forms, &x, &r);
  if (!ok) set_error(errval);
  else if (result) *result = r;
  return ok;
}

/* Keeps prompt and printing policy in the host; evaluation stays in libtau. */
void tau_eval_stream(FILE *input, tau_form_callback callback, void *ctx) {
  if (!input || !callback) {
    snprintf(last_error, sizeof last_error,
             "tau_eval_stream: input and callback must be non-NULL");
    return;
  }
  Rd reader = {input, 1};
  for (;;) {
    EvalNextCtx x = {&reader, NIL};
    V *result;
    if (protect(eval_next, &x, &result)) {
      if (result == eof_marker) return;
      callback(x.value, NULL, ctx);
    } else {
      set_error(errval);
      char error[sizeof last_error];
      snprintf(error, sizeof error, "%s", last_error);
      int c;
      while ((c = getc(input)) != '\n' && c != EOF) {}
      callback(NULL, error, ctx);
      if (c == EOF) return;
    }
  }
}

/* ---------- primitives for modules (import itself is in lib/core.tl) ---------- */
PRIM(p_read_file) { /* (read-file "path") : every form in the file, as a list */
  const char *path = sarg(&a, "read-file");
  FILE *f = fopen(path, "r");
  if (!f) die("read-file: cannot open %s", path);
  V *forms;
  if (!read_all(f, &forms)) raise_value(errval);
  return forms;
}

/* lib/NAME.tl files other than core.tl, compiled in by the Makefile as {name, source} */
static const struct { const char *name, *src; } builtin_modules[] = {
#include "stdlib.inc"
    {NULL, NULL}};
PRIM(p_builtin_module) { /* (%builtin-module "io") : the module's forms, or nil */
  const char *m = sarg(&a, "%builtin-module");
  for (int i = 0; builtin_modules[i].name; i++) {
    if (strcmp(builtin_modules[i].name, m)) continue;
    V *forms;
    if (!read_all(open_string(builtin_modules[i].src), &forms)) raise_value(errval);
    return forms;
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
    if (access(path, R_OK) == 0) return str(GC_STRDUP(path));
  }
}

/* ---------- startup ---------- */
/* lib/core.tl, turned into a C string literal by the Makefile */
static const char core[] =
#include "core.inc"
    ;

static void *gmp_alloc(size_t n) { return GC_MALLOC_ATOMIC(n); }
static void *gmp_realloc(void *p, size_t old, size_t n) { (void)old; return GC_REALLOC(p, n); }
static void gmp_free(void *p, size_t n) { (void)p; (void)n; }

static int tau_start(const char *const *args, size_t count) {
  static int start_state; /* -1 failed, 0 not started, 1 ready */
  if (start_state) return start_state > 0;
  start_state = -1;
  GC_INIT();
  /* a write to a process that has exited fails with EPIPE instead of killing
   * the program; spawn restores the default for the commands it runs */
  signal(SIGPIPE, SIG_IGN);
  /* GMP allocates its limbs from the GC, which frees them with their values */
  mp_set_memory_functions(gmp_alloc, gmp_realloc, gmp_free);
  GC_expand_hp(64 << 20); /* start big: avoids constant heap growth/unmapping */
  eof_marker = mk(T_NIL);
  init_symbols();
  V *arglist = NIL, **tail = &arglist;
  for (size_t i = 0; i < count; i++)
    tail = push(tail, str(GC_STRDUP(args[i] ? args[i] : "")));
  init_prim_num();
  init_prim_coll();
  init_prim_misc();
  init_prim_io();
  init_prim_str();
  init_prim_system();
  defprim("read-file", p_read_file); defprim("eval", p_eval);
  defprim("symbol", p_symbol); defprim("%find-module", p_find_module);
  defprim("%builtin-module", p_builtin_module); defprim("%globals", p_globals);

  /* args: defined before the core library, so it is a core name (core/args) */
  intern("args")->sym.gval = arglist;

  /* Load the core library, then rebase it as the module `core` (see the end of
   * lib/core.tl), so redefining a core name in user code can't break it. */
  FILE *f = open_string(core);
  int ok = run_stream(f, NULL);
  fclose(f);
  V *forms;
  if (!ok) return 0;
  if (!read_all(open_string(core), &forms)) { set_error(errval); return 0; }
  intern("%core-forms")->sym.gval = forms;
  if (!tau_eval_string("(%rebase-core)")) return 0;
  start_state = 1;
  return 1;
}

/* ---------- public API ---------- */
bool tau_init(void) { return tau_start(NULL, 0); }
bool tau_init_args(const char *const *args, size_t count) {
  if (count && !args) {
    snprintf(last_error, sizeof last_error, "tau_init_args: args is NULL");
    return false;
  }
  return tau_start(args, count);
}
const char *tau_last_error(void) { return last_error[0] ? last_error : "unknown error"; }
void tau_set_module_dir(const char *dir) { module_dir = GC_STRDUP(dir ? dir : "."); }

tau_val *tau_read(const char *src) {
  V *forms;
  if (!read_all(open_string(src ? src : ""), &forms)) {
    set_error(errval);
    return NULL;
  }
  return cons(S_do, forms);
}

static V *eval_c(void *form) { return eval_copy(form); }
tau_val *tau_eval(tau_val *form) {
  V *r;
  if (!form) return NULL;
  if (!protect(eval_c, form, &r)) { set_error(errval); return NULL; }
  if (r->t == T_RECUR) { snprintf(last_error, sizeof last_error, "recur used outside a function or loop"); return NULL; }
  return r;
}
tau_val *tau_eval_string(const char *src) {
  FILE *f = open_string(src ? src : "");
  V *r = NULL;
  int ok = run_stream(f, &r);
  fclose(f);
  return ok ? r : NULL;
}
tau_val *tau_load_file(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) { snprintf(last_error, sizeof last_error, "cannot open %s", path); return NULL; }
  V *r = NULL;
  int ok = run_stream(f, &r);
  fclose(f);
  return ok ? r : NULL;
}

typedef struct { V *fn, *args; } ApplyCtx;
static V *apply_c(void *vctx) { ApplyCtx *x = vctx; return apply(x->fn, x->args); }
tau_val *tau_apply(tau_val *fn, tau_val *args) {
  ApplyCtx x = {fn, args};
  V *r;
  if (!protect(apply_c, &x, &r)) { set_error(errval); return NULL; }
  return r;
}

void tau_defprim(const char *name, tau_prim fn) { defprim(GC_STRDUP(name), fn); }
void tau_define(const char *name, tau_val *v) { intern(name)->sym.gval = v; }
tau_val *tau_global(const char *name) { return intern(name)->sym.gval; }

struct tau_pin { V *v; };
tau_pin *tau_pin_val(tau_val *v) {
  tau_pin *p = GC_MALLOC_UNCOLLECTABLE(sizeof *p); /* a root, scanned by the GC */
  p->v = v;
  return p;
}
tau_val *tau_pinned(const tau_pin *p) { return p ? p->v : NULL; }
void tau_unpin(tau_pin *p) { if (p) GC_FREE(p); }

_Noreturn void tau_error(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  char *msg;
  if (vasprintf(&msg, fmt, ap) < 0) msg = NULL;
  va_end(ap);
  V *s = str(GC_STRDUP(msg ? msg : "out of memory"));
  free(msg);
  raise_value(s);
}

tau_val *tau_nil(void) { return NIL; }
tau_val *tau_true(void) { return TRUE; }
tau_val *tau_int(long i) { return num(i); }
tau_val *tau_float(double d) { return flt(d); }
tau_val *tau_string(const char *s) { return str(GC_STRDUP(s ? s : "")); }
tau_val *tau_cons(tau_val *a, tau_val *d) { return cons(a, d); }

bool tau_is_nil(const tau_val *v) { return v->t == T_NIL; }
bool tau_is_true(const tau_val *v) { return v->t == T_TRUE; }
bool tau_is_pair(const tau_val *v) { return v->t == T_CONS; }
bool tau_is_number(const tau_val *v) { return isnum((V *)v); }
bool tau_is_int(const tau_val *v) { return isint((V *)v); }
bool tau_is_string(const tau_val *v) { return v->t == T_STR; }
bool tau_is_symbol(const tau_val *v) { return v->t == T_SYM; }
tau_val *tau_car(tau_val *v) { return iscons(v) ? car(v) : NIL; }
tau_val *tau_cdr(tau_val *v) { return iscons(v) ? cdr(v) : NIL; }
double tau_to_double(tau_val *v) { return isnum(v) ? num_dbl(v) : 0.0; }
const char *tau_string_value(tau_val *v) {
  return v->t == T_STR ? v->str : v->t == T_SYM ? v->sym.name : NULL;
}
const char *tau_to_text(tau_val *v, bool readable) {
  return readable ? vstr(v) : join(cons(v, NIL), 0, "");
}
