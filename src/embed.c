/* Embedding: interpreter startup and the public API
 * of tau.h. The REPL and script runner in main.c are built on it. */
#include "tau_internal.h"
#include "tau.h"

#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <string.h>

static int start_state; /* -1 failed, 0 not started, 1 ready */
static char last_error[512];
static V *last_error_val;

static void set_errorf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(last_error, sizeof last_error, fmt ? fmt : "unknown error", ap);
  va_end(ap);
  last_error_val = NULL;
}

static void set_error(V *err) {
  last_error_val = err;
  snprintf(last_error, sizeof last_error, "%s", err->t == T_STR ? err->str : vstr(err));
}

static bool require_init(const char *who) {
  if (start_state > 0) return true;
  set_errorf("%s: tau_init() has not been called", who);
  return false;
}

/* ---------- reading and running forms ---------- */
static FILE *open_string(const char *src) { /* src is nonempty */
  FILE *f = open_source(src);
  if (!f) set_errorf("failed to open input buffer");
  return f;
}
static int read_string_forms(const char *src, V **forms) {
  if (!src || !*src) { *forms = NIL; return 1; }
  FILE *f = open_string(src);
  if (!f) return 0;
  if (!read_all_forms(f, forms)) { set_error(errval); return 0; }
  return 1;
}

/* One reader/evaluator step for both whole streams and the recoverable REPL. */
static V *eval_next(void *ctx) {
  V *form = read1(ctx);
  if (form == eof_marker) return eof_marker;
  V *value = eval_top(form);
  if (value->t == T_RECUR) die("recur used outside a function or loop");
  return value;
}

static V *run_forms(void *ctx) {
  V *last = NIL;
  for (;;) {
    V *next = eval_next(ctx);
    if (next == eof_marker) return last;
    last = next;
  }
}

/* Evaluate each of a list of forms (unchanged: each runs as a copy). */
static V *run_form_list(void *forms) {
  V *last = NIL;
  for (V *l = forms; iscons(l); l = cdr(l)) {
    last = eval_copy(car(l));
    if (last->t == T_RECUR) die("recur used outside a function or loop");
  }
  return last;
}

static int run_stream(FILE *f, V **result) {
  Rd reader = {f, 1, 0};
  V *r;
  int ok = protect(run_forms, &reader, &r);
  if (!ok) set_error(errval);
  else if (result) *result = r;
  return ok;
}
static int run_string(const char *src, V **result) {
  if (!src || !*src) {
    if (result) *result = NIL;
    return 1;
  }
  FILE *f = open_string(src);
  if (!f) return 0;
  int ok = run_stream(f, result);
  fclose(f);
  return ok;
}

/* Keeps prompt and printing policy in the host; evaluation stays in libtau. */
void tau_eval_stream(FILE *input, tau_form_callback callback, void *ctx) {
  if (!require_init(__func__)) return;
  if (!input || !callback) {
    set_errorf("tau_eval_stream: input and callback must be non-NULL");
    return;
  }
  Rd reader = {input, 1, 0};
  for (;;) {
    reader.depth = 0;
    V *result;
    if (protect(eval_next, &reader, &result)) {
      if (result == eof_marker) return;
      callback(result, NULL, ctx);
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

/* ---------- startup ---------- */
/* lib/core.tl, turned into a C string literal by the Makefile */
static const char core[] =
#include "core.inc"
    ;

static void *gmp_alloc(size_t n) { return GC_MALLOC_ATOMIC(n); }
static void *gmp_realloc(void *p, size_t old, size_t n) { (void)old; return GC_REALLOC(p, n); }
static void gmp_free(void *p, size_t n) { (void)p; (void)n; }

static int tau_start(const char *const *args, size_t count) {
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
    tail = push(tail, mkstr(GC_STRDUP(args[i] ? args[i] : "")));
  init_prim_num();
  init_prim_coll();
  init_prim_order();
  init_prim_misc();
  init_prim_io();
  init_prim_str();
  init_prim_system();
  init_modules();

  /* args: defined before the core library, so it is a core name (core/args) */
  intern("args")->sym.gval = arglist;

  /* Load the core library, then rebase it as the module `core` (see the end of
   * lib/core.tl), so redefining a core name in user code can't break it. */
  V *forms, *r;
  if (!read_string_forms(core, &forms)) return 0;
  if (!protect(run_form_list, forms, &r)) { set_error(errval); return 0; }
  intern("%core-forms")->sym.gval = forms;
  if (!run_string("(%rebase-core)", NULL)) return 0;
  start_state = 1;
  return 1;
}

/* ---------- lifecycle & configuration ---------- */
const char *tau_version(void) { return TAU_VERSION_STRING; }
bool tau_init(void) { return tau_start(NULL, 0) != 0; }
bool tau_init_args(const char *const *args, size_t count) {
  if (count && !args) {
    set_errorf("tau_init_args: args is NULL");
    return false;
  }
  return tau_start(args, count) != 0;
}
bool tau_is_initialized(void) { return start_state > 0; }

void tau_set_module_dir(const char *dir) {
  module_set_dir(dir, start_state > 0);
}
void tau_set_output(FILE *out) {
  tau_out = out;
  io_set_stdout(out);
}
FILE *tau_get_output(void) { return current_out(); }

/* ---------- errors ---------- */
const char *tau_last_error(void) { return last_error[0] ? last_error : "unknown error"; }
tau_val *tau_last_error_val(void) { return last_error_val; }
void tau_clear_error(void) { last_error[0] = 0; last_error_val = NULL; }

TAU_NORETURN void tau_error(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vdie(fmt, ap);
}
TAU_NORETURN void tau_throw(tau_val *val) { raise_value(val ? val : NIL); }

/* ---------- reading, evaluation & calls ---------- */
tau_val *tau_read(const char *src) {
  if (!require_init(__func__)) return NULL;
  V *forms;
  return read_string_forms(src, &forms) ? cons(S_do, forms) : NULL;
}

static V *eval_c(void *form) { return eval_copy(form); }
tau_val *tau_eval(tau_val *form) {
  if (!require_init(__func__)) return NULL;
  if (!form) { set_errorf("tau_eval: form is NULL"); return NULL; }
  V *r;
  if (!protect(eval_c, form, &r)) { set_error(errval); return NULL; }
  if (r->t == T_RECUR) { set_errorf("recur used outside a function or loop"); return NULL; }
  return r;
}
tau_val *tau_eval_string(const char *src) {
  if (!require_init(__func__)) return NULL;
  V *r = NULL;
  return run_string(src, &r) ? r : NULL;
}
tau_val *tau_load_file(const char *path) {
  if (!require_init(__func__)) return NULL;
  if (!path) { set_errorf("tau_load_file: path is NULL"); return NULL; }
  FILE *f = fopen(path, "r");
  if (!f) { set_errorf("cannot open %s", path); return NULL; }
  V *r = NULL;
  int ok = run_stream(f, &r);
  fclose(f);
  return ok ? r : NULL;
}

typedef struct { V *fn, *args; } ApplyCtx;
static V *apply_c(void *vctx) { ApplyCtx *x = vctx; return apply(x->fn, x->args); }
tau_val *tau_apply(tau_val *fn, tau_val *args) {
  if (!require_init(__func__)) return NULL;
  if (!fn) { set_errorf("tau_apply: fn is NULL"); return NULL; }
  ApplyCtx x = {fn, args ? args : NIL};
  V *r;
  if (!protect(apply_c, &x, &r)) { set_error(errval); return NULL; }
  return r;
}
tau_val *tau_call(tau_val *fn, size_t argc, tau_val *const *argv) {
  if (!require_init(__func__)) return NULL;
  if (!fn) { set_errorf("tau_call: fn is NULL"); return NULL; }
  if (argc && !argv) { set_errorf("tau_call: argv is NULL"); return NULL; }
  V *args = NIL, **t = &args;
  for (size_t i = 0; i < argc; i++) t = push(t, argv[i] ? argv[i] : NIL);
  return tau_apply(fn, args);
}

/* ---------- globals & host primitives ---------- */
void tau_defprim(const char *name, tau_prim fn) {
  if (!require_init(__func__) || !name || !fn) return;
  defprim(GC_STRDUP(name), fn);
}
tau_val *tau_make_prim(const char *name, tau_prim_ctx fn, void *ctx) {
  if (!require_init(__func__) || !fn) return NULL;
  return mkprim(GC_STRDUP(name ? name : "host-fn"), NULL, fn, ctx);
}
void tau_defprim_ctx(const char *name, tau_prim_ctx fn, void *ctx) {
  if (!require_init(__func__) || !name || !fn) return;
  tau_define(name, tau_make_prim(name, fn, ctx));
}
void tau_define(const char *name, tau_val *v) {
  if (!require_init(__func__) || !name) return;
  intern(name)->sym.gval = v ? v : NIL;
}
tau_val *tau_global(const char *name) {
  if (!require_init(__func__) || !name) return NULL;
  return intern(name)->sym.gval;
}

/* ---------- GC pinning ---------- */
struct tau_pin { V *v; };
tau_pin *tau_pin_val(tau_val *v) {
  if (!require_init(__func__)) return NULL;
  tau_pin *p = GC_MALLOC_UNCOLLECTABLE(sizeof *p); /* a root, scanned by the GC */
  p->v = v;
  return p;
}
tau_val *tau_pinned(const tau_pin *p) { return p ? p->v : NULL; }
void tau_unpin(tau_pin *p) { if (p) GC_FREE(p); }

/* ---------- scalar constructors ---------- */
tau_val *tau_nil(void) { return NIL; }
tau_val *tau_true(void) { return TRUE; }
tau_val *tau_bool(bool b) { return b ? TRUE : NIL; }
tau_val *tau_int(long i) { return require_init(__func__) ? num(i) : NULL; }
tau_val *tau_float(double d) { return require_init(__func__) ? flt(d) : NULL; }
tau_val *tau_string(const char *s) {
  return require_init(__func__) ? mkstr(GC_STRDUP(s ? s : "")) : NULL;
}
tau_val *tau_string_n(const char *s, size_t len) {
  if (!require_init(__func__)) return NULL;
  return (!s || len == 0) ? mkstr("") : strn(s, len);
}
tau_val *tau_symbol(const char *name) {
  return (require_init(__func__) && name && *name) ? intern(name) : NULL;
}
tau_val *tau_keyword(const char *name) {
  if (!require_init(__func__) || !name || !*name) return NULL;
  if (name[0] == ':') return intern(name);
  char stack[256];
  size_t n = strlen(name);
  char *buf = n + 2 <= sizeof stack ? stack : GC_MALLOC_ATOMIC(n + 2);
  buf[0] = ':';
  memcpy(buf + 1, name, n + 1);
  return intern(buf);
}

/* ---------- opaque host userdata ---------- */
static void userdata_finalize(void *obj, void *data) {
  (void)data;
  V *v = obj;
  if (v->ud.finalizer) {
    v->ud.finalizer(v->ud.ptr);
    v->ud.finalizer = NULL;
  }
}
tau_val *tau_userdata(const char *tag, void *ptr, tau_finalizer finalizer) {
  if (!require_init(__func__)) return NULL;
  V *v = mk(T_USERDATA);
  v->ud.tag = tag ? GC_STRDUP(tag) : NULL;
  v->ud.ptr = ptr;
  v->ud.finalizer = finalizer;
  if (finalizer) GC_register_finalizer(v, userdata_finalize, NULL, NULL, NULL);
  return v;
}
bool tau_is_userdata(const tau_val *v, const char *tag) {
  if (!v || v->t != T_USERDATA) return false;
  if (!tag) return true;
  return v->ud.tag && strcmp(v->ud.tag, tag) == 0;
}
void *tau_userdata_ptr(const tau_val *v, const char *tag) {
  return tau_is_userdata(v, tag) ? v->ud.ptr : NULL;
}
const char *tau_userdata_tag(const tau_val *v) {
  return (v && v->t == T_USERDATA) ? v->ud.tag : NULL;
}

/* ---------- predicates & inspection ---------- */
bool tau_is_nil(const tau_val *v) { return v && v->t == T_NIL; }
bool tau_is_true(const tau_val *v) { return v && v->t == T_TRUE; }
bool tau_is_bool(const tau_val *v) { return v && (v->t == T_NIL || v->t == T_TRUE); }
bool tau_is_pair(const tau_val *v) { return v && v->t == T_CONS; }
bool tau_is_number(const tau_val *v) { return v && isnum((V *)v); }
bool tau_is_int(const tau_val *v) { return v && isint((V *)v); }
bool tau_is_float(const tau_val *v) { return v && v->t == T_FLT; }
bool tau_is_string(const tau_val *v) { return v && v->t == T_STR; }
bool tau_is_symbol(const tau_val *v) { return v && v->t == T_SYM; }
bool tau_is_keyword(const tau_val *v) { return v && iskw((V *)v); }
bool tau_is_vector(const tau_val *v) { return v && v->t == T_VEC; }
bool tau_is_map(const tau_val *v) { return v && v->t == T_MAP; }
bool tau_is_set(const tau_val *v) { return v && v->t == T_SET; }
bool tau_is_fn(const tau_val *v) { return v && (v->t == T_FN || v->t == T_PRIM); }

bool tau_equal(const tau_val *a, const tau_val *b) {
  if (!a || !b) return a == b;
  return equal((V *)a, (V *)b) != 0;
}
bool tau_to_int(const tau_val *v, long *out) {
  if (!v || v->t != T_INT) return false;
  if (out) *out = v->i;
  return true;
}
double tau_to_double(const tau_val *v) { return v && isnum((V *)v) ? num_dbl((V *)v) : 0.0; }
const char *tau_string_value(const tau_val *v) {
  if (!v) return NULL;
  return v->t == T_STR ? v->str : v->t == T_SYM ? v->sym.name : NULL;
}
const char *tau_to_text(tau_val *v, bool readable) {
  if (!v || !require_init(__func__)) return NULL;
  return readable ? vstr(v) : join(cons(v, NIL), 0, "");
}

/* ---------- lists ---------- */
tau_val *tau_cons(tau_val *a, tau_val *d) {
  return require_init(__func__) ? cons(a ? a : NIL, d ? d : NIL) : NULL;
}
tau_val *tau_car(tau_val *v) { return v && iscons(v) ? car(v) : NIL; }
tau_val *tau_cdr(tau_val *v) { return v && iscons(v) ? cdr(v) : NIL; }
size_t tau_list_len(const tau_val *v) {
  return v && iscons((V *)v) ? (size_t)list_length((V *)v) : 0;
}

/* ---------- vectors ---------- */
tau_val *tau_vec_new(void) { return require_init(__func__) ? coll(T_VEC, 0) : NULL; }
tau_val *tau_vec_from(tau_val *const *elems, size_t n) {
  if (!require_init(__func__) || n > (size_t)INT_MAX || (n && !elems)) return NULL;
  V *v = coll(T_VEC, (int)n);
  for (size_t i = 0; i < n; i++) v->vec.e[i] = elems[i] ? elems[i] : NIL;
  return v;
}
tau_val *tau_vec_push(tau_val *vec, tau_val *elem) {
  return (require_init(__func__) && vec && vec->t == T_VEC) ? vec_push(vec, elem ? elem : NIL) : NULL;
}
size_t tau_vec_len(const tau_val *vec) { return (vec && vec->t == T_VEC) ? (size_t)vec->vec.n : 0; }
tau_val *tau_vec_get(const tau_val *vec, size_t index) {
  return (vec && vec->t == T_VEC && index < (size_t)vec->vec.n) ? vec->vec.e[index] : NULL;
}

/* ---------- maps ---------- */
tau_val *tau_map_new(void) { return require_init(__func__) ? coll(T_MAP, 0) : NULL; }
tau_val *tau_map_put(tau_val *map, tau_val *key, tau_val *val) {
  return (require_init(__func__) && map && map->t == T_MAP && key)
             ? map_put(map, key, val ? val : NIL)
             : NULL;
}
tau_val *tau_map_del(tau_val *map, tau_val *key) {
  return (require_init(__func__) && map && map->t == T_MAP && key) ? map_del(map, key) : NULL;
}
tau_val *tau_map_get(const tau_val *map, tau_val *key) {
  if (!map || map->t != T_MAP || !key) return NULL;
  V *e = hm_find((V *)map, key);
  return e ? cdr(e) : NULL;
}
size_t tau_map_len(const tau_val *map) { return (map && map->t == T_MAP) ? (size_t)map->vec.n : 0; }
tau_val *tau_map_entries(const tau_val *map) {
  return (require_init(__func__) && map && map->t == T_MAP) ? seq((V *)map) : NULL;
}

/* ---------- sets ---------- */
tau_val *tau_set_new(void) { return require_init(__func__) ? coll(T_SET, 0) : NULL; }
tau_val *tau_set_add(tau_val *set, tau_val *elem) {
  return (require_init(__func__) && set && set->t == T_SET && elem) ? set_add(set, elem) : NULL;
}
tau_val *tau_set_del(tau_val *set, tau_val *elem) {
  return (require_init(__func__) && set && set->t == T_SET && elem) ? map_del(set, elem) : NULL;
}
bool tau_set_has(const tau_val *set, tau_val *elem) {
  return set && set->t == T_SET && elem && hm_find((V *)set, elem) != NULL;
}
size_t tau_set_len(const tau_val *set) { return (set && set->t == T_SET) ? (size_t)set->vec.n : 0; }
