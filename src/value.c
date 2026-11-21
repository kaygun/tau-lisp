/* Objects, symbols, errors, equality, persistent vectors, and generic
 * collection helpers. Maps and sets are hash tries, in hamt.c. */
#include "tau.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

V Nil = {.t = T_NIL}, True = {.t = T_TRUE};

/* ---------- errors ----------
 * An error is a value: a message string from die (and the error function), or
 * any value given to throw. Raising one jumps to the innermost handler (try,
 * unwind-protect, or the top level, which prints it). */
jmp_buf *errjmp;
V *errval;
_Noreturn void raise_value(V *v) {
  errval = v;
  fflush(stdout);
  if (errjmp) longjmp(*errjmp, 1);
  fprintf(stderr, "error: %s\n", v->t == T_STR ? v->str : tname(v)); /* no handler yet */
  exit(1);
}
_Noreturn void die(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  char *msg;
  if (vasprintf(&msg, fmt, ap) < 0) msg = NULL;
  va_end(ap);
  V *s = str(GC_STRDUP(msg ? msg : "out of memory"));
  free(msg);
  raise_value(s);
}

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
V *num(long i) {
  if (i >= -SMALL_MIN && i < SMALL_MAX) return &small_ints[i + SMALL_MIN];
  V *v = mk(T_INT);
  v->i = i;
  return v;
}
V *flt(double d) { V *v = mk(T_FLT); v->d = d; return v; }
V *big(mpz_srcptr z) {
  if (mpz_fits_slong_p(z)) return num(mpz_get_si(z));
  V *v = mk(T_BIG);
  mpz_init_set(v->z, z);
  return v;
}
void get_mpz(mpz_ptr out, V *x) {
  if (x->t == T_BIG) mpz_set(out, x->z);
  else mpz_set_si(out, x->i);
}
double num_dbl(V *x) {
  return x->t == T_FLT ? x->d : x->t == T_BIG ? mpz_get_d(x->z) : (double)x->i;
}
V *str(const char *s) { V *v = mk(T_STR); v->str = s; return v; }
V *take_str(char *buf) { V *s = str(GC_STRDUP(buf)); free(buf); return s; }
V *strn(const char *s, size_t n) {
  char *b = GC_MALLOC_ATOMIC(n + 1);
  memcpy(b, s, n);
  b[n] = 0;
  return str(b);
}
static V *vec_cap(int n, int cap) {
  V *v = mk(T_VEC);
  v->vec.n = n;
  v->vec.cap = cap;
  v->vec.e = GC_MALLOC(sizeof(V *) * (size_t)cap + 1);
  v->vec.used = GC_MALLOC_ATOMIC(sizeof(int));
  *v->vec.used = n;
  return v;
}
/* a vector of n (unfilled) slots, or an empty set or map (n must be 0) */
V *coll(int t, int n) {
  if (t == T_VEC) return vec_cap(n, n < 4 ? 4 : n);
  return mk(t); /* hash trie: root NULL, count 0 */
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
                               "recur", "node", "stream", "int"};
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

/* ---------- persistent vectors (maps and sets live in hamt.c) ---------- */
/* a fresh, unshared copy holding the first min(n, c->n) elements of c */
V *vcopy(V *c, int n) {
  V *r = coll(T_VEC, n);
  int m = c->vec.n < n ? c->vec.n : n;
  memcpy(r->vec.e, c->vec.e, sizeof(V *) * (size_t)m);
  return r;
}
/* append in place when this version owns the end of the shared buffer,
 * otherwise into a buffer of double size */
V *vec_push(V *v, V *x) {
  int n = v->vec.n;
  V *r;
  if (*v->vec.used == n && n < v->vec.cap) {
    r = mk(T_VEC);
    r->vec = v->vec;
  } else {
    r = vec_cap(n, 2 * n + 4);
    memcpy(r->vec.e, v->vec.e, sizeof(V *) * (size_t)n);
  }
  r->vec.e[n] = x;
  r->vec.n = n + 1;
  *r->vec.used = n + 1;
  return r;
}

V *coll_get(V *c, V *k, V *dflt) {
  switch (c->t) {
  case T_VEC:
    if (k->t == T_BIG) return dflt; /* far outside any vector */
    if (k->t != T_INT) die("get: vector index must be an integer, got %s", tname(k));
    return k->i >= 0 && k->i < c->vec.n ? c->vec.e[k->i] : dflt;
  case T_MAP: { V *f = hm_find(c, k); return f ? cdr(f) : dflt; }
  case T_SET: return hm_find(c, k) ? k : dflt;
  case T_CONS: case T_NIL:
    if (k->t == T_BIG) return dflt;
    if (k->t != T_INT) die("get: list index must be an integer, got %s", tname(k));
    for (long i = k->i; iscons(c); c = cdr(c), i--) if (!i) return car(c);
    return dflt;
  }
  die("get: %s is not a collection", tname(c));
}

V *coll_conj(V *c, V *x) {
  switch (c->t) {
  case T_NIL: case T_CONS: return cons(x, c);
  case T_VEC: return vec_push(c, x);
  case T_SET: return set_add(c, x);
  case T_MAP:
    if (x->t != T_VEC || x->vec.n != 2) die("conj: map entries must be [k v]");
    return map_put(c, x->vec.e[0], x->vec.e[1]);
  }
  die("conj: %s is not a collection", tname(c));
}
V *from_list(int t, V *list) {
  if (t != T_VEC && t != T_SET && t != T_MAP) return list;
  V *r = coll(t, 0);
  for (; iscons(list); list = cdr(list)) r = coll_conj(r, car(list));
  return r;
}
V *map_from_flat(V *kvs) {
  V *m = coll(T_MAP, 0);
  for (; iscons(kvs); kvs = cdr(cdr(kvs))) {
    if (!iscons(cdr(kvs))) die("a map needs an even number of keys and values");
    m = map_put(m, car(kvs), car(cdr(kvs)));
  }
  return m;
}

void defprim(const char *name, Prim f) {
  V *p = mk(T_PRIM);
  p->prim.name = name;
  p->prim.f = f;
  intern(name)->sym.gval = p;
}

/* any collection -> list; a map yields a list of [k v] vectors */
V *seq(V *c) {
  if (c->t == T_NIL || c->t == T_CONS) return c;
  if (c->t != T_VEC && c->t != T_SET && c->t != T_MAP) die("seq: %s is not a collection", tname(c));
  V *head = NIL, **t = &head, **e = entries(c);
  for (int i = 0; i < c->vec.n; i++) {
    if (c->t != T_MAP) { t = push(t, e[i]); continue; }
    V *p = coll(T_VEC, 2);
    p->vec.e[0] = e[2 * i];
    p->vec.e[1] = e[2 * i + 1];
    t = push(t, p);
  }
  return head;
}
