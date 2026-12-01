/* Values, numbers, symbols, and primitive registration. */
#include "tau_internal.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

V Nil = {.t = T_NIL}, True = {.t = T_TRUE};
FILE *tau_out;

/* ---------- constructors ---------- */
V *mk(int t) { V *v = GC_MALLOC(sizeof(V)); v->t = t; return v; }
V *cons(V *a, V *d) { V *v = mk(T_CONS); v->c.a = a; v->c.d = d; return v; }
V *list2(V *a, V *b) { return cons(a, cons(b, NIL)); }
long list_length(V *l) {
  long n = 0;
  for (; iscons(l); l = cdr(l)) n++;
  return n;
}
/* integers in [-SMALL_MIN, SMALL_MAX) are preallocated and shared */
enum { SMALL_MIN = 128, SMALL_MAX = 1024 };
static V small_ints[SMALL_MIN + SMALL_MAX];
static V *mk_atomic(int t) {
  V *v = GC_MALLOC_ATOMIC(sizeof(V));
  v->t = t;
  v->lit = 0;
  return v;
}
V *num(long i) {
  if (i >= -SMALL_MIN && i < SMALL_MAX) return &small_ints[i + SMALL_MIN];
  V *v = mk_atomic(T_INT);
  v->i = i;
  return v;
}
V *flt(double d) { V *v = mk_atomic(T_FLT); v->d = d; return v; }
V *take_big(mpz_ptr z) {
  if (mpz_fits_slong_p(z)) {
    V *v = num(mpz_get_si(z));
    mpz_clear(z);
    return v;
  }
  V *v = mk(T_BIG);
  mpz_init(v->z);
  mpz_swap(v->z, z);
  mpz_clear(z);
  return v;
}
double num_dbl(V *x) {
  return x->t == T_FLT ? x->d : x->t == T_BIG ? mpz_get_d(x->z) : (double)x->i;
}
int num_cmp(V *x, V *y) {
  if (x->t == T_INT && y->t == T_INT) return cmp_long(x->i, y->i);
  if (x->t == T_BIG || y->t == T_BIG) {
    if (isint(x) && isint(y)) {
      if (x->t != T_BIG) return mpz_sgn(y->z) > 0 ? -1 : 1; /* a T_BIG is beyond any long */
      if (y->t != T_BIG) return mpz_sgn(x->z) > 0 ? 1 : -1;
      return cmp_long(mpz_cmp(x->z, y->z), 0);
    }
    V *b = x->t == T_BIG ? x : y, *f = x->t == T_BIG ? y : x;
    if (isnan(f->d)) return 2;
    int c = cmp_long(mpz_cmp_d(b->z, f->d), 0);
    return b == x ? c : -c;
  }
  long double p = x->t == T_INT ? (long double)x->i : (long double)x->d;
  long double q = y->t == T_INT ? (long double)y->i : (long double)y->d;
  if (isnan(p) || isnan(q)) return 2; /* unordered: every relational chain fails */
  return (p > q) - (p < q);
}
V *parse_number(const char *s) {
  if (!*s) return NULL;
  char *end;
  errno = 0;
  long i = strtol(s, &end, 10);
  if (!*end && errno != ERANGE) return num(i);
  if (!*end) {
    const char *p = s;
    while (isspace((unsigned char)*p)) p++;
    mpz_t z;
    if (mpz_init_set_str(z, p + (*p == '+'), 10) == 0) return take_big(z);
  }
  double d = strtod(s, &end);
  return !*end ? flt(d) : NULL;
}
V *mkstr(const char *s) { V *v = mk(T_STR); v->str = s; return v; }
V *take_str(char *buf) { V *s = mkstr(GC_STRDUP(buf)); free(buf); return s; }
V *strn(const char *s, size_t n) {
  char *b = GC_MALLOC_ATOMIC(n + 1);
  memcpy(b, s, n);
  b[n] = 0;
  return mkstr(b);
}
/* ---------- symbols ---------- */
enum { NBUCKETS = 4096 };
static V *symtab[NBUCKETS]; /* chained hash table; symbols live forever */
static unsigned strhash(const char *s) {
  unsigned h = 2166136261u; /* FNV-1a */
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}
V *intern(const char *name) {
  V **bucket = &symtab[strhash(name) % NBUCKETS];
  for (V *s = *bucket; s; s = s->sym.next)
    if (!strcmp(s->sym.name, name)) return s;
  V *s = mk(T_SYM);
  s->sym.name = GC_STRDUP(name);
  s->sym.next = *bucket;
  *bucket = s;
  return s;
}

/* every symbol that has a global definition */
V *global_names(void) {
  V *names = NIL;
  for (int i = 0; i < NBUCKETS; i++)
    for (V *s = symtab[i]; s; s = s->sym.next)
      if (s->sym.gval) names = cons(s, names);
  return names;
}

V *S_quote, *S_qq, *S_unq, *S_unqs, *S_amp, *S_under, *S_when, *S_do;

void init_symbols(void) {
  S_quote = intern("quote"); S_qq = intern("quasiquote"); S_unq = intern("unquote");
  S_unqs = intern("unquote-splicing"); S_amp = intern("&"); S_under = intern("_");
  S_when = intern(":when"); S_do = intern("do");
  static const struct { const char *name; int form; } forms[] = {
    {"quote", F_QUOTE}, {"quasiquote", F_QQ}, {"if", F_IF}, {"do", F_DO}, {"let", F_LET},
    {"lambda", F_LAMBDA},
    {"macro", F_MACRO}, {"def", F_DEF},
    {"recur", F_RECUR}, {"match", F_MATCH}, {"try", F_TRY},
  };
  for (size_t i = 0; i < sizeof forms / sizeof *forms; i++) intern(forms[i].name)->sym.form = forms[i].form;
  for (int i = 0; i < SMALL_MIN + SMALL_MAX; i++) {
    small_ints[i].t = T_INT;
    small_ints[i].i = i - SMALL_MIN;
  }
}

static const char *tnames[] = {"nil", "bool", "int", "float", "symbol", "string", "list",
                               "vector", "set", "map", "fn", "fn", "macro",
                               "recur", "node", "stream", "int", "userdata"};
const char *tname(V *x) { return tnames[x->t]; }
V *type_kw(V *x) {
  static V *kw[sizeof tnames / sizeof *tnames];
  if (!kw[x->t]) {
    char b[32];
    snprintf(b, sizeof b, ":%s", tnames[x->t]);
    kw[x->t] = intern(b);
  }
  return kw[x->t];
}
const char *name_of(V *sym) { return sym != NIL ? sym->sym.name : "anonymous"; }

V *mkprim(const char *name, Prim f, PrimCtx f_ctx, void *ctx) {
  V *p = mk(T_PRIM);
  p->prim.name = name;
  p->prim.f = f;
  p->prim.f_ctx = f_ctx;
  p->prim.ctx = ctx;
  return p;
}

void defprim(const char *name, Prim f) {
  intern(name)->sym.gval = mkprim(name, f, NULL, NULL);
}
