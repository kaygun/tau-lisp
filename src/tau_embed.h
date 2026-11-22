/* tau-lisp embedding API: link with -ltau -lgc -lgmp -lm.
 *
 *   tau_init();
 *   tau_val *v = tau_eval_string("(+ 1 2)");
 *   if (!v) fprintf(stderr, "%s\n", tau_last_error());
 *   else printf("%g\n", tau_to_double(v));
 *
 * Values live on the Boehm GC heap. The GC sees the C stack, registers and
 * other GC memory, but not memory from malloc: a value that only malloc'd
 * memory (or a static variable) refers to must be held with tau_pin.
 *
 * An error raised in tau-lisp code, or by tau_error in a host primitive,
 * returns NULL from the tau_eval* / tau_read / tau_load_file call that ran
 * it, with the message in tau_last_error(). Errors unwind with longjmp, so a
 * host primitive must not hold malloc'd memory or other resources across a
 * call that may raise one (tau_error, tau_apply, the conversion helpers).
 */
#ifndef TAU_EMBED_H
#define TAU_EMBED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct V tau_val;
/* A host primitive receives its evaluated arguments as a list. */
typedef tau_val *(*tau_prim)(tau_val *args);

/* Starts the GC and loads the core library. Call once, early in main.
   Returns false (with tau_last_error) if the core library fails to load. */
bool tau_init(void);
/* Like tau_init, with the values exposed as the Lisp global `args`. */
bool tau_init_args(const char *const *args, size_t count);

/* The message of the last error, valid until the next tau_* call that can fail. */
const char *tau_last_error(void);

/* Every form in src, as one (do form...) form; NULL on a syntax error. */
tau_val *tau_read(const char *src);
/* Evaluates a form at top level; the form itself is not modified. */
tau_val *tau_eval(tau_val *form);
tau_val *tau_eval_string(const char *src);   /* tau_eval(tau_read(src)) */
/* Runs every form in a file; NULL if it cannot be opened or a form fails. */
tau_val *tau_load_file(const char *path);
/* Reads and evaluates one form at a time until EOF. The callback receives a
   value with error == NULL, or NULL with an error message valid during the
   callback. Errors discard the rest of their input line, then continue. */
typedef void (*tau_form_callback)(tau_val *value, const char *error, void *ctx);
void tau_eval_stream(FILE *input, tau_form_callback callback, void *ctx);
/* Calls a function value with a list of arguments. */
tau_val *tau_apply(tau_val *fn, tau_val *args);

/* Defines (or redefines) a global name as a host primitive or a value. */
void tau_defprim(const char *name, tau_prim fn);
void tau_define(const char *name, tau_val *v);
tau_val *tau_global(const char *name);       /* NULL if undefined */

/* Directory searched first by import (default "."). */
void tau_set_module_dir(const char *dir);

/* Keeps v alive while only non-GC memory refers to it. */
typedef struct tau_pin tau_pin;
tau_pin *tau_pin_val(tau_val *v);
tau_val *tau_pinned(const tau_pin *p);
void tau_unpin(tau_pin *p);                  /* NULL is ignored */

/* Raises an error from a host primitive (does not return). */
_Noreturn void tau_error(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Values */
tau_val *tau_nil(void);
tau_val *tau_true(void);
tau_val *tau_int(long i);
tau_val *tau_float(double d);
tau_val *tau_string(const char *s);          /* copies s */
tau_val *tau_cons(tau_val *a, tau_val *d);

bool tau_is_nil(const tau_val *v);
bool tau_is_true(const tau_val *v);          /* t */
bool tau_is_pair(const tau_val *v);
bool tau_is_number(const tau_val *v);
bool tau_is_int(const tau_val *v);
bool tau_is_string(const tau_val *v);
bool tau_is_symbol(const tau_val *v);        /* keywords included */
tau_val *tau_car(tau_val *v);                /* nil for a non-pair */
tau_val *tau_cdr(tau_val *v);
double tau_to_double(tau_val *v);            /* any number; 0 otherwise */
const char *tau_string_value(tau_val *v);    /* string or symbol text; NULL otherwise */
/* Printed text (readable: strings quoted), on the GC heap. */
const char *tau_to_text(tau_val *v, bool readable);

#endif
