/* tau-lisp: internal interpreter definitions.
 *
 * A new implementation of the eval/apply core of McCarthy's 1960 paper,
 * "Recursive Functions of Symbolic Expressions", extended with:
 *   - pattern-matching let / lambda parameters / match / loop
 *   - literals: '(list) `(quasi) [vector] #{set} {hash map}, ints and floats
 *
 * Module map:
 *   value.c      objects, numbers, symbols, primitive registration
 *   error.c      raised values and protected calls
 *   collection.c vectors and generic collection operations
 *   hamt.c       equality, hashing, and hash tries for maps and sets
 *   print.c      printer
 *   read.c       reader
 *   env.c        lexical bindings and pattern matching
 *   eval.c       quasiquote, special forms, eval/apply, recur
 *   prim_num.c   numbers (ints and floats)
 *   prim_coll.c  lists, vectors, sets, maps, range, map/filter/foldl
 *   prim_order.c value comparison and stable sort
 *   prim_misc.c  equality, types, output, str, errors, apply
 *   prim_io.c    streams (files, devices, processes)
 *   prim_str.c   string functions for the string module
 *   prim_system.c  random numbers, time and regexes for their modules
 *   module.c     C primitives used by the Tau module loader
 *   embed.c      startup, the core library, the public embedding API (tau.h)
 *   main.c       REPL and script runner
 *   ../lib/core.tl  the core library, in tau-lisp (macros, small functions)
 *   ../lib/NAME.tl   built-in modules such as io, compiled in like core.tl
 *
 * Memory is managed by the Boehm GC.
 */
#ifndef TAU_INTERNAL_H
#define TAU_INTERNAL_H

#include <gc.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h> /* before gmp.h, for mpz_out_str */
#include <gmp.h>

typedef struct tau_val V;
typedef struct tau_env Env;
/* Primitives receive their evaluated arguments as a list. */
typedef V *(*Prim)(V *args);
typedef V *(*PrimCtx)(V *args, void *ctx);

enum { T_NIL, T_TRUE, T_INT, T_FLT, T_SYM, T_STR, T_CONS, T_VEC, T_SET, T_MAP,
       T_FN, T_PRIM, T_MAC, T_RECUR, T_NODE, T_STREAM,
       T_BIG, /* an integer outside the range of long; (type x) is still :int */
       T_USERDATA /* opaque host pointer with optional tag and GC finalizer */ };

struct tau_val {
  int t;
  union {
    int lit;   /* collections: reader-made literal whose elements are all constants */
    int arity; /* T_FN: number of parameters if they are distinct plain symbols, else -1 */
  };
  union {
    long i;
    double d;
    /* T_BIG. Integers are canonical: a value that fits in a long is always a
     * T_INT, so a T_BIG never equals a T_INT. Limbs come from the GC. */
    mpz_t z;
    struct { const char *name; V *gval; V *next; int form; } sym; /* form: special-form id */
    const char *str;
    struct { V *a, *d; } c;
    /* Vector: n elements in e. The buffer holds cap slots and is shared
     * between versions: *used is how many are filled, so a value whose
     * n == *used may append in place without disturbing older versions, which
     * only ever look at their own first n elements.
     * Set and map: n entries in the hash trie at root (hamt.c). */
    struct { int n, cap; V **e; int *used; V *root; } vec;
    /* file, device or pipe; f is NULL once closed. pid > 0 for a child
     * process, whose exit status close stores; err holds its separately
     * captured stderr. */
    struct { FILE *f, *err; const char *name; int pid; short status, binary; } io;
    struct { V *name, *params, *body; Env *env; } fn; /* env: where it was created */
    struct { const char *name; Prim f; PrimCtx f_ctx; void *ctx; } prim;
    struct { const char *tag; void *ptr; void (*finalizer)(void *); } ud;
  };
};

extern V Nil, True;
#define NIL (&Nil)
#define TRUE (&True)
#define car(x) ((x)->c.a)
#define cdr(x) ((x)->c.d)
static inline int iscons(V *x) { return x->t == T_CONS; }
static inline int iscoll(V *x) {
  return x->t == T_CONS || x->t == T_VEC || x->t == T_SET || x->t == T_MAP;
}
static inline int iskw(V *x) { return x->t == T_SYM && x->sym.name[0] == ':'; }
static inline int isint(V *x) { return x->t == T_INT || x->t == T_BIG; }
static inline int isnum(V *x) { return isint(x) || x->t == T_FLT; }
static inline int cmp_long(long x, long y) { return (x > y) - (x < y); }
static inline V *boolv(int b) { return b ? TRUE : NIL; }

/* special forms, dispatched by sym.form */
enum { F_NONE, F_QUOTE, F_QQ, F_IF, F_DO, F_LET, F_LAMBDA, F_MACRO, F_DEF,
       F_RECUR, F_MATCH, F_TRY };

/* symbols the reader, printer and evaluator compare against */
extern V *S_quote, *S_qq, *S_unq, *S_unqs, *S_amp, *S_under, *S_when, *S_do;

/* default output stream for print/println/io/stdout (NULL means stdout) */
extern FILE *tau_out;
static inline FILE *current_out(void) { return tau_out ? tau_out : stdout; }

/* error.c */
extern V *errval;                      /* the error being raised */
extern int eval_depth;                 /* current C recursion depth in eval */
extern int value_depth;                /* current C recursion depth inside a nested value */
enum { TAU_MAX_EVAL_DEPTH = 2000, TAU_MAX_READ_DEPTH = 1024, TAU_MAX_VALUE_DEPTH = 10000 };
_Noreturn void raise_value(V *v);
_Noreturn void vdie(const char *fmt, va_list ap);
_Noreturn void die(const char *fmt, ...); /* raise a formatted message string */
/* Every recursive walk of a value calls descend() at each collection, and
 * decrements value_depth when done with it, as NESTED does around e; protect
 * restores it after an error. print counts levels itself, so as not to raise. */
#define TOO_DEEP "maximum value nesting depth exceeded"
static inline void descend(void) {
  if (value_depth >= TAU_MAX_VALUE_DEPTH) die(TOO_DEEP);
  value_depth++;
}
#define NESTED(e) ({ descend(); __auto_type r_ = (e); value_depth--; r_; })
/* Call fn(ctx), catching an error: 1 with the result in *r, or 0 with the
 * error in errval. */
int protect(V *(*fn)(void *), void *ctx, V **r);
/* Run cleanup after either outcome. An error from cleanup takes precedence. */
V *protect_cleanup(V *(*body)(void *), void *ctx, V *(*cleanup)(void *), void *cleanup_ctx);

/* value.c */
V *mk(int t);
V *mkprim(const char *name, Prim f, PrimCtx f_ctx, void *ctx);
V *cons(V *a, V *d);
/* Build a list front to back:  V *h = NIL, **t = &h;  t = push(t, x); ... */
static inline V **push(V **t, V *x) { *t = cons(x, NIL); return &cdr(*t); }
V *list2(V *a, V *b);
long list_length(V *l);           /* the number of conses in l */
V *num(long i);
V *flt(double d);
V *take_big(mpz_ptr z);           /* consume a temporary GMP integer, canonicalizing to T_INT */
double num_dbl(V *x);             /* a number as a double */
int num_cmp(V *x, V *y);          /* -1, 0, 1 by value; 2 if either is NaN */
V *parse_number(const char *s);   /* int, big int, or float from decimal text; NULL if invalid */
V *mkstr(const char *s);
V *take_str(char *buf);          /* a string copied from malloc'd buf, which is freed */
V *strn(const char *s, size_t n); /* a new string of the first n bytes of s */
V *intern(const char *name);
V *global_names(void);            /* every symbol with a global definition */
void init_symbols(void);
const char *tname(V *x);
V *type_kw(V *x);                 /* :int, :list, ... (what (type x) returns) */
const char *name_of(V *sym);      /* a function name symbol, or "anonymous" */
void defprim(const char *name, Prim f);

/* collection.c */
V *coll(int t, int n);
V *vec_suffix(V *v, int start); /* copy [start, length), with start in range */
V *vec_push(V *v, V *x);
V *vec_copy(V *c);              /* fresh vector in collection iteration order */
V *vec_from_bytes(const unsigned char *bytes, int len);
V *seq(V *c);
V *coll_get(V *c, V *k, V *dflt); /* (get c k dflt); also used to call collections */
V *coll_conj(V *c, V *x);              /* list: prepend; vector: append; set/map: add */
V *from_list(int t, V *list);     /* collection of type t from a list (else the list) */

typedef struct {
  V *list;
  V **items;
  int remaining;
  int pairs;
} CollIter;

CollIter coll_iter(V *c);
static inline long coll_iter_size(const CollIter *it) {
  return it->list ? list_length(it->list) : it->remaining;
}
int coll_vector_size(const CollIter *it);
static inline V *vec2(V *a, V *b) {
  V *v = coll(T_VEC, 2);
  v->vec.e[0] = a;
  v->vec.e[1] = b;
  return v;
}
/* NULL means end of input. Tau nil is an ordinary element. */
static inline V *coll_next(CollIter *it) {
  if (it->list) {
    if (!iscons(it->list)) return NULL;
    V *x = car(it->list);
    it->list = cdr(it->list);
    return x;
  }
  if (!it->remaining) return NULL;
  it->remaining--;
  if (!it->pairs) return *it->items++;
  V **entry = it->items;
  it->items += 2;
  return vec2(entry[0], entry[1]);
}

/* hamt.c: equality, and maps and sets (a set stores each element as its own value) */
int equal(V *a, V *b);
V *hm_find(V *c, V *k); /* entry (key . value), or NULL */
V *set_add(V *s, V *x);
V *map_put(V *m, V *k, V *val);
V *map_del(V *m, V *k); /* also removes set elements */
V **entries(V *c); /* vector/set elements, or map k0 v0 k1 v1 ... */
static inline size_t entry_slots(const V *c) {
  return (c->t == T_MAP ? 2u : 1u) * (size_t)c->vec.n;
}

/* print.c */
void print(V *x, FILE *f, int readable);
FILE *open_buffer(char **buf, size_t *len); /* a memory stream, or an error */
V *close_buffer(FILE *f, char **buf);       /* its text, or NULL if print went too deep */
const char *text(V *x, int readable);       /* printed text of one value, or NULL likewise */
const char *vstr(V *x);                     /* readable text for messages; never NULL */
V *join(V *values, int readable, const char *sep); /* printed elements of a collection */

/* Raise an error unless s is open and, when binary is 0 or 1, of that kind. */
void check_stream(V *s, const char *who, int binary);
_Noreturn void stream_error(V *s, const char *who, int err); /* err: an errno */
void write_text(V *s, const char *str, const char *who); /* to an open text stream */

/* read.c */
typedef struct { FILE *f; int line; int depth; } Rd;
extern V *eof_marker;
V *read1(Rd *r);
FILE *open_source(const char *src); /* nonempty source string */
int read_all_forms(FILE *f, V **forms); /* owns f; 0 leaves the reader error in errval */
V *source_diagnostic(const char *source); /* nil on success, or [zero-based line, reader error] */

/* module.c */
void module_set_dir(const char *dir, int copy);
void init_modules(void);

/* env.c */
V *env_lookup(V *sym, Env *env);
Env *env_bind(V *sym, V *value, Env *env);
Env *env_bind_argv(V *params, V *const *argv, int argc, Env *env);
int match_pattern(V *pat, V *value, Env **env);

/* eval.c */
V *eval_top(V *form);
V *eval_copy(V *form);             /* eval a copy, at top level: the form is unchanged */
V *apply(V *f, V *args);
V *apply1(V *f, V *x);
V *apply2(V *f, V *x, V *y);

/* primitives: PRIM(p_foo) { ... } defines one, with its argument list a */
#define PRIM(name) static V *name(__attribute__((unused)) V *a)
static inline V *arg(V **a, const char *who) {
  if (!iscons(*a)) die("%s: too few arguments", who);
  V *x = car(*a);
  *a = cdr(*a);
  return x;
}
static inline long iarg(V **a, const char *who) {
  V *x = arg(a, who);
  if (x->t == T_BIG) die("%s: integer %s is too large", who, vstr(x));
  if (x->t != T_INT) die("%s: expected an integer, got %s", who, tname(x));
  return x->i;
}
static inline const char *sarg(V **a, const char *who) {
  V *x = arg(a, who);
  if (x->t != T_STR) die("%s: expected a string, got %s", who, tname(x));
  return x->str;
}
void init_prim_num(void);
void init_prim_coll(void);
void init_prim_order(void);
void init_prim_misc(void);
void init_prim_io(void);
void init_prim_str(void);
void init_prim_system(void);
void io_set_stdout(FILE *f);

#endif /* TAU_INTERNAL_H */
