/* tau-lisp public embedding API.
 *
 * Link against libtau (static or shared) using pkg-config:
 *   cc host.c $(pkg-config --cflags --libs tau)
 * or directly:
 *   cc host.c -ltau -lgc -lgmp -lm
 *
 * Quick start:
 *   if (!tau_init()) { fprintf(stderr, "%s\n", tau_last_error()); return 1; }
 *   tau_val *v = tau_eval_string("(+ 1 2)");
 *   if (!v) fprintf(stderr, "%s\n", tau_last_error());
 *   else printf("%g\n", tau_to_double(v));
 *
 * Memory & GC:
 *   Values live on the Boehm GC heap. The GC scans the C stack, registers,
 *   and GC-allocated memory, but NOT malloc'd memory: a value kept only in
 *   malloc'd storage must be pinned with tau_pin_val() until released with
 *   tau_unpin().
 *
 * Errors & host primitives:
 *   An error raised in tau-lisp code, or via tau_error() / tau_throw() in a
 *   host primitive, returns NULL from the enclosing tau_eval* / tau_read /
 *   tau_load_file / tau_apply / tau_call call, with the message available in
 *   tau_last_error() and the raw raised value in tau_last_error_val().
 *   Errors unwind via longjmp, so host primitives must not hold unreleased
 *   malloc'd memory or OS resources across calls that can raise an error.
 *
 *   Functions that work directly on values (tau_equal, tau_map_put, ...) pass
 *   any error to the nearest handler. If there is none, as when the host
 *   calls them directly, the process prints the error and exits.
 *
 * Process-wide notes:
 *   There is one interpreter per process, and it is not thread-safe.
 *   tau_init() installs SIG_IGN for SIGPIPE (so writing to a closed child
 *   pipe raises a Lisp error instead of terminating the process) and directs
 *   GMP allocations to the Boehm GC.
 */
#ifndef TAU_H
#define TAU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define TAU_VERSION_MAJOR 0
#define TAU_VERSION_MINOR 1
#define TAU_VERSION_PATCH 0
#define TAU_VERSION_STRING "0.1.0"

#if defined(__GNUC__) || defined(__clang__)
#  define TAU_API __attribute__((visibility("default")))
#  define TAU_PRINTF(fmt_idx, arg_idx) __attribute__((format(printf, fmt_idx, arg_idx)))
#else
#  define TAU_API
#  define TAU_PRINTF(fmt_idx, arg_idx)
#endif

#if defined(__cplusplus)
#  define TAU_NORETURN [[noreturn]]
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#  define TAU_NORETURN _Noreturn
#elif defined(__GNUC__) || defined(__clang__)
#  define TAU_NORETURN __attribute__((noreturn))
#else
#  define TAU_NORETURN
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tau_val tau_val;

/* Host primitive callbacks. Args are passed as a Lisp list of evaluated values. */
typedef tau_val *(*tau_prim)(tau_val *args);
typedef tau_val *(*tau_prim_ctx)(tau_val *args, void *ctx);

/* Finalizer invoked when an opaque host userdata value is garbage-collected. */
typedef void (*tau_finalizer)(void *ptr);

/* ---------- lifecycle & configuration ---------- */

/* Library version string (TAU_VERSION_STRING). */
TAU_API const char *tau_version(void);

/* Starts the GC and loads the core library. Idempotent; call once early in main.
 * Returns false (with tau_last_error()) if the core library fails to load. */
TAU_API bool tau_init(void);
/* Like tau_init(), exposing args[0..count-1] as the Lisp global `args`. */
TAU_API bool tau_init_args(const char *const *args, size_t count);
/* True once tau_init() / tau_init_args() has succeeded. */
TAU_API bool tau_is_initialized(void);

/* Directory searched first by import (default "."). */
TAU_API void tau_set_module_dir(const char *dir);

/* Redirects print / println / io/stdout to `out` (NULL restores stdout). */
TAU_API void tau_set_output(FILE *out);
TAU_API FILE *tau_get_output(void);

/* ---------- errors ---------- */

/* Message of the last error, valid until the next tau_* call that can fail. */
TAU_API const char *tau_last_error(void);
/* Raw Lisp value of the last raised error (NULL if none or cleared). */
TAU_API tau_val *tau_last_error_val(void);
/* Clears the stored last error message and value. */
TAU_API void tau_clear_error(void);

/* Raises an error from a host primitive (does not return). */
TAU_API TAU_NORETURN void tau_error(const char *fmt, ...) TAU_PRINTF(1, 2);
/* Raises an arbitrary Lisp value from a host primitive (does not return). */
TAU_API TAU_NORETURN void tau_throw(tau_val *val);

/* ---------- reading, evaluation & calls ---------- */

/* Every form in src, as one (do form...) form; NULL on a syntax error. */
TAU_API tau_val *tau_read(const char *src);
/* Evaluates a form at top level; the form itself is not modified. */
TAU_API tau_val *tau_eval(tau_val *form);
/* Reads and evaluates every form in src, returning the last value (or nil). */
TAU_API tau_val *tau_eval_string(const char *src);
/* Runs every form in a file; NULL if it cannot be opened or a form fails. */
TAU_API tau_val *tau_load_file(const char *path);

/* Reads and evaluates one form at a time until EOF. The callback receives a
 * value with error == NULL, or NULL with an error message valid during the
 * callback. Errors discard the rest of their input line, then continue. */
typedef void (*tau_form_callback)(tau_val *value, const char *error, void *ctx);
TAU_API void tau_eval_stream(FILE *input, tau_form_callback callback, void *ctx);

/* Calls a function value with a list of arguments, or an array of arguments. */
TAU_API tau_val *tau_apply(tau_val *fn, tau_val *args);
TAU_API tau_val *tau_call(tau_val *fn, size_t argc, tau_val *const *argv);

/* ---------- globals & host primitives ---------- */

/* Defines (or redefines) a global name as a host primitive or a value. */
TAU_API void tau_defprim(const char *name, tau_prim fn);
TAU_API void tau_defprim_ctx(const char *name, tau_prim_ctx fn, void *ctx);
/* Creates a first-class primitive function value without binding a global. */
TAU_API tau_val *tau_make_prim(const char *name, tau_prim_ctx fn, void *ctx);
TAU_API void tau_define(const char *name, tau_val *v);
TAU_API tau_val *tau_global(const char *name); /* NULL if undefined */

/* ---------- GC pinning ---------- */

/* Keeps v alive while only non-GC memory refers to it. */
typedef struct tau_pin tau_pin;
TAU_API tau_pin *tau_pin_val(tau_val *v);
TAU_API tau_val *tau_pinned(const tau_pin *p);
TAU_API void tau_unpin(tau_pin *p); /* NULL is ignored */

/* ---------- scalar constructors ---------- */

TAU_API tau_val *tau_nil(void);
TAU_API tau_val *tau_true(void);
TAU_API tau_val *tau_bool(bool b);
TAU_API tau_val *tau_int(long i);
TAU_API tau_val *tau_float(double d);
TAU_API tau_val *tau_string(const char *s);                 /* copies s */
TAU_API tau_val *tau_string_n(const char *s, size_t len);   /* copies len bytes */
TAU_API tau_val *tau_symbol(const char *name);
TAU_API tau_val *tau_keyword(const char *name);             /* adds leading ':' if absent */

/* ---------- opaque host userdata ---------- */

/* Wraps a host pointer with an optional type tag and optional GC finalizer. */
TAU_API tau_val *tau_userdata(const char *tag, void *ptr, tau_finalizer finalizer);
/* True if v is userdata and (tag == NULL || strcmp(v.tag, tag) == 0). */
TAU_API bool tau_is_userdata(const tau_val *v, const char *tag);
/* Returns the wrapped pointer if tau_is_userdata(v, tag), else NULL. */
TAU_API void *tau_userdata_ptr(const tau_val *v, const char *tag);
/* Returns the tag string of userdata v, or NULL if not userdata / untagged. */
TAU_API const char *tau_userdata_tag(const tau_val *v);

/* ---------- predicates & inspection (all NULL-safe) ---------- */

TAU_API bool tau_is_nil(const tau_val *v);
TAU_API bool tau_is_true(const tau_val *v);      /* t */
TAU_API bool tau_is_bool(const tau_val *v);      /* nil or t */
TAU_API bool tau_is_pair(const tau_val *v);
TAU_API bool tau_is_number(const tau_val *v);
TAU_API bool tau_is_int(const tau_val *v);
TAU_API bool tau_is_float(const tau_val *v);
TAU_API bool tau_is_string(const tau_val *v);
TAU_API bool tau_is_symbol(const tau_val *v);    /* keywords included */
TAU_API bool tau_is_keyword(const tau_val *v);
TAU_API bool tau_is_vector(const tau_val *v);
TAU_API bool tau_is_map(const tau_val *v);
TAU_API bool tau_is_set(const tau_val *v);
TAU_API bool tau_is_fn(const tau_val *v);        /* Lisp fn or host primitive */

/* Structural equality (same semantics as Lisp `=`). */
TAU_API bool tau_equal(const tau_val *a, const tau_val *b);

/* Extracts a C long if v is an integer that fits in long; false otherwise. */
TAU_API bool tau_to_int(const tau_val *v, long *out);
/* Any number as double; 0.0 otherwise. */
TAU_API double tau_to_double(const tau_val *v);
/* String or symbol text; NULL otherwise. */
TAU_API const char *tau_string_value(const tau_val *v);
/* Printed text (readable: strings quoted), on the GC heap; NULL if v is
 * NULL or nested too deeply to print (see tau_last_error()). */
TAU_API const char *tau_to_text(tau_val *v, bool readable);

/* ---------- lists ---------- */

TAU_API tau_val *tau_cons(tau_val *a, tau_val *d);
TAU_API tau_val *tau_car(tau_val *v);            /* nil for a non-pair */
TAU_API tau_val *tau_cdr(tau_val *v);            /* nil for a non-pair */
TAU_API size_t tau_list_len(const tau_val *v);   /* 0 for non-pair */

/* ---------- vectors ---------- */

TAU_API tau_val *tau_vec_new(void);
TAU_API tau_val *tau_vec_from(tau_val *const *elems, size_t n);
TAU_API tau_val *tau_vec_push(tau_val *vec, tau_val *elem);
TAU_API size_t tau_vec_len(const tau_val *vec);
TAU_API tau_val *tau_vec_get(const tau_val *vec, size_t index); /* NULL if out of range */

/* ---------- maps ---------- */

TAU_API tau_val *tau_map_new(void);
TAU_API tau_val *tau_map_put(tau_val *map, tau_val *key, tau_val *val);
TAU_API tau_val *tau_map_del(tau_val *map, tau_val *key);
TAU_API tau_val *tau_map_get(const tau_val *map, tau_val *key); /* NULL if absent */
TAU_API size_t tau_map_len(const tau_val *map);
TAU_API tau_val *tau_map_entries(const tau_val *map);           /* list of [k v] vectors */

/* ---------- sets ---------- */

TAU_API tau_val *tau_set_new(void);
TAU_API tau_val *tau_set_add(tau_val *set, tau_val *elem);
TAU_API tau_val *tau_set_del(tau_val *set, tau_val *elem);
TAU_API bool tau_set_has(const tau_val *set, tau_val *elem);
TAU_API size_t tau_set_len(const tau_val *set);

#ifdef __cplusplus
}
#endif

#endif /* TAU_H */
