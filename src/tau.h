/* tau-lisp: a small, immutable-by-default Lisp-1.
 *
 * A new implementation of the eval/apply core of McCarthy's 1960 paper,
 * "Recursive Functions of Symbolic Expressions", extended with:
 *   - pattern-matching let / lambda parameters / match / loop
 *   - literals: '(list) `(quasi) [vector] #{set} {hash map}, ints and floats
 *
 * Module map:
 *   value.c      objects, symbols, errors, equality, persistent vectors
 *   hamt.c       hash tries for maps and sets
 *   print.c      printer
 *   read.c       reader
 *   eval.c       environments, patterns, quasiquote, eval/apply, loop/recur
 *   prim_num.c   numbers (ints and floats)
 *   prim_coll.c  lists, vectors, sets, maps, range, map/filter/foldl
 *   prim_misc.c  equality, types, output, str, errors, apply
 *   prim_io.c    streams (files, devices, processes)
 *   prim_str.c   string functions for the string module
 *   prim_system.c  random numbers, time and regexes for their modules
 *   embed.c      startup, the core library, module primitives, the embedding
 *                API (tau_embed.h)
 *   main.c       REPL and script runner
 *   ../lib/core.tl  the core library, in tau-lisp (macros, small functions)
 *   ../lib/NAME.tl   built-in modules such as io, compiled in like core.tl
 *
 * Dependencies point downward only (hamt.c and value.c use each other for
 * equality and hashing of nested collections):
 *   main -> prim_* -> eval -> read/print -> hamt <-> value
 *
 * Memory is managed by the Boehm GC.
 */
#ifndef TAU_H
#define TAU_H

#include <gc.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h> /* before gmp.h, for mpz_out_str */
#include <gmp.h>

typedef struct V V;
/* Primitives receive their evaluated arguments as a list. */
typedef V *(*Prim)(V *args);

enum { T_NIL, T_TRUE, T_INT, T_FLT, T_SYM, T_STR, T_CONS, T_VEC, T_SET, T_MAP,
       T_FN, T_PRIM, T_MAC, T_RECUR, T_NODE, T_STREAM,
       T_BIG /* an integer outside the range of long; (type x) is still :int */ };

struct V {
  int t;
  int lit; /* reader-made collection literal whose elements are all constants */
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
    struct { V **k; } node; /* trie node: 16 slots */
    /* file, device or pipe; f is NULL once closed. pid > 0 for a child
     * process, whose exit status close stores; err holds its separately
     * captured stderr. */
    struct { FILE *f, *err; const char *name; int pid; short status, binary; } io;
    struct { V *name, *params, *body, *env; } fn; /* env: where it was created */
    struct { const char *name; Prim f; } prim;
  };
};

extern V Nil, True;
#define NIL (&Nil)
#define TRUE (&True)
#define car(x) ((x)->c.a)
#define cdr(x) ((x)->c.d)
static inline int iscons(V *x) { return x->t == T_CONS; }
static inline int iskw(V *x) { return x->t == T_SYM && x->sym.name[0] == ':'; }
static inline int isint(V *x) { return x->t == T_INT || x->t == T_BIG; }
static inline int isnum(V *x) { return isint(x) || x->t == T_FLT; }
static inline V *boolv(int b) { return b ? TRUE : NIL; }

/* special forms, dispatched by sym.form */
enum { F_NONE, F_QUOTE, F_QQ, F_IF, F_DO, F_LET, F_LAMBDA, F_MACRO, F_DEF,
       F_RECUR, F_MATCH, F_TRY };

/* symbols the reader, printer and evaluator compare against */
extern V *S_quote, *S_qq, *S_unq, *S_unqs, *S_amp, *S_under, *S_when, *S_do;

/* value.c */
extern jmp_buf *errjmp;
extern V *errval;                      /* the error being raised */
_Noreturn void raise_value(V *v);
_Noreturn void die(const char *fmt, ...); /* raise a formatted message string */
V *mk(int t);
V *cons(V *a, V *d);
/* Build a list front to back:  V *h = NIL, **t = &h;  t = push(t, x); ... */
static inline V **push(V **t, V *x) { *t = cons(x, NIL); return &cdr(*t); }
V *list2(V *a, V *b);
long list_length(V *l);           /* the number of conses in l */
V *num(long i);
V *flt(double d);
V *big(mpz_srcptr z);             /* the integer z: a T_INT when it fits, else a T_BIG */
void get_mpz(mpz_ptr out, V *x);  /* an integer value into an initialized mpz */
double num_dbl(V *x);             /* a number as a double */
int num_cmp(V *x, V *y);          /* -1, 0, 1 by value; 2 if either is NaN (prim_num.c) */
V *str(const char *s);
V *take_str(char *buf);          /* a string copied from malloc'd buf, which is freed */
V *strn(const char *s, size_t n); /* a new string of the first n bytes of s */
V *coll(int t, int n);
V *intern(const char *name);
V *global_names(void);            /* every symbol with a global definition */
void init_symbols(void);
int equal(V *a, V *b);
V *vcopy(V *c, int n);
V *vec_push(V *v, V *x);
V *seq(V *c);
V *coll_get(V *c, V *k, V *dflt); /* (get c k dflt); also used to call collections */
V *coll_conj(V *c, V *x);              /* list: prepend; vector: append; set/map: add */
V *from_list(int t, V *list);     /* collection of type t from a list (else the list) */
V *map_from_flat(V *kvs);         /* map from a list k1 v1 k2 v2 ... */
const char *tname(V *x);
V *type_kw(V *x);                 /* :int, :list, ... (what (type x) returns) */
const char *name_of(V *sym);      /* a function name symbol, or "anonymous" */
void defprim(const char *name, Prim f);

/* hamt.c: maps and sets (a set stores each element as its own value) */
V *hm_find(V *c, V *k); /* entry (key . value), or NULL */
V *set_add(V *s, V *x);
V *map_put(V *m, V *k, V *val);
V *map_del(V *m, V *k); /* also removes set elements */
V **entries(V *c); /* vector: elems; set: elems; map: k0 v0 k1 v1 ...; count is vec.n */

/* print.c */
void print(V *x, FILE *f, int readable);
char *vstr(V *x);                                  /* readable text of one value */
char *join(V *list, int readable, const char *sep); /* printed elements of a list */

/* read.c */
typedef struct { FILE *f; int line; } Rd;
extern V *eof_marker;
V *read1(Rd *r);

/* eval.c */
V *eval(V *x, V *env);
V *eval_copy(V *form);             /* eval a copy, at top level: the form is unchanged */
V *apply(V *f, V *args);
/* Call fn(ctx), catching an error: 1 with the result in *r, or 0 with the
 * error in errval. */
int protect(V *(*fn)(void *), void *ctx, V **r);

/* embed.c (the public API is in tau_embed.h) */
int tau_start(V *args);              /* GC, primitives, core library; args = the script's args */
int tau_run_stream(FILE *f, V **r);  /* evaluate every form in f: 1 with the last value, or 0 */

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
void init_prim_misc(void);
void init_prim_io(void);
void init_prim_str(void);
void init_prim_system(void);

#endif
