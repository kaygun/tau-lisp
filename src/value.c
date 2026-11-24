/* Values, symbols, primitive registration, and structural equality. */
#include "tau_internal.h"

#include <ctype.h>
#include <errno.h>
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
void get_mpz(mpz_ptr out, V *x) {
  if (x->t == T_BIG) mpz_set(out, x->z);
  else mpz_set_si(out, x->i);
}
double num_dbl(V *x) {
  return x->t == T_FLT ? x->d : x->t == T_BIG ? mpz_get_d(x->z) : (double)x->i;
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

/* ---------- equality (structural; 1 and 1.0 are different values) ---------- */
int equal(V *a, V *b) {
  for (; a != b && iscons(a) && iscons(b); a = cdr(a), b = cdr(b)) /* lists: loop on the tail */
    if (!equal(car(a), car(b))) return 0;
  if (a == b) return 1;
  if (a->t != b->t) return 0;
  switch (a->t) {
  case T_INT: return a->i == b->i;
  case T_BIG: return mpz_cmp(a->z, b->z) == 0;
  case T_FLT: return a->d == b->d;
  case T_STR: return !strcmp(a->str, b->str);
  case T_VEC:
    if (a->vec.n != b->vec.n) return 0;
    for (int i = 0; i < a->vec.n; i++)
      if (!equal(a->vec.e[i], b->vec.e[i])) return 0;
    return 1;
  case T_SET: case T_MAP: { /* same size, and every entry of a found in b */
    if (a->vec.n != b->vec.n) return 0;
    V **e = entries(a);
    int w = a->t == T_MAP ? 2 : 1;
    for (int i = 0; i < a->vec.n; i++) {
      V *f = hm_find(b, e[w * i]);
      if (!f || (w == 2 && !equal(e[2 * i + 1], cdr(f)))) return 0;
    }
    return 1;
  }
  }
  return 0;
}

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
