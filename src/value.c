/* Objects, symbols, errors, equality, and persistent (copy-on-write)
 * collections. Sets and maps are small arrays searched linearly. */
#include "tau.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

V Nil = {.t = T_NIL}, True = {.t = T_TRUE};

/* ---------- errors ---------- */
jmp_buf *errjmp;
_Noreturn void die(const char *fmt, ...) {
  va_list ap;
  fflush(stdout);
  va_start(ap, fmt);
  fputs("error: ", stderr);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
  va_end(ap);
  if (errjmp) longjmp(*errjmp, 1);
  exit(1);
}

/* ---------- constructors ---------- */
V *mk(int t) { V *v = GC_MALLOC(sizeof(V)); v->t = t; return v; }
V *cons(V *a, V *d) { V *v = mk(T_CONS); v->c.a = a; v->c.d = d; return v; }
V *list2(V *a, V *b) { return cons(a, cons(b, NIL)); }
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
V *str(const char *s) { V *v = mk(T_STR); v->str = s; return v; }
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

V *S_quote, *S_qq, *S_unq, *S_unqs, *S_if, *S_cond, *S_let, *S_fn, *S_define,
    *S_macro, *S_loop, *S_recur, *S_do, *S_match, *S_and, *S_or, *S_closure,
    *S_with, *S_amp, *S_under, *S_when, *S_else;

void init_symbols(void) {
  S_quote = intern("quote"); S_qq = intern("quasiquote"); S_unq = intern("unquote");
  S_unqs = intern("unquote-splicing"); S_if = intern("if"); S_cond = intern("cond");
  S_let = intern("let"); S_fn = intern("lambda"); S_define = intern("def");
  S_macro = intern("macro"); S_loop = intern("loop"); S_recur = intern("recur");
  S_do = intern("do"); S_match = intern("match"); S_and = intern("and"); S_or = intern("or");
  S_closure = intern("closure"); S_with = intern("with-closure"); S_amp = intern("&");
  S_under = intern("_"); S_when = intern(":when"); S_else = intern("else");
  struct { V *s; int f; } forms[] = {
    {S_quote, F_QUOTE}, {S_qq, F_QQ}, {S_if, F_IF}, {S_cond, F_COND}, {S_and, F_AND},
    {S_or, F_OR}, {S_do, F_DO}, {S_let, F_LET}, {S_fn, F_LAMBDA}, {S_macro, F_MACRO},
    {S_define, F_DEF}, {S_closure, F_CLOSURE}, {S_with, F_WITH}, {S_recur, F_RECUR},
    {S_loop, F_LOOP}, {S_match, F_MATCH},
  };
  for (size_t i = 0; i < sizeof forms / sizeof *forms; i++) forms[i].s->sym.form = forms[i].f;
  for (int i = 0; i < SMALL_MIN + SMALL_MAX; i++) {
    small_ints[i].t = T_INT;
    small_ints[i].i = i - SMALL_MIN;
  }
}

const char *tname(V *x) {
  static const char *n[] = {"nil", "bool", "int", "float", "symbol", "string", "list",
                            "vector", "set", "map", "fn", "fn", "closure", "macro", "recur",
                            "node"};
  return n[x->t];
}

/* ---------- equality (structural; 1 and 1.0 are different values) ---------- */
int equal(V *a, V *b) {
  for (; a != b && iscons(a) && iscons(b); a = cdr(a), b = cdr(b)) /* lists: loop on the tail */
    if (!equal(car(a), car(b))) return 0;
  if (a == b) return 1;
  if (a->t != b->t) return 0;
  switch (a->t) {
  case T_INT: return a->i == b->i;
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
    if (k->t != T_INT) die("get: vector index must be an integer");
    return k->i >= 0 && k->i < c->vec.n ? c->vec.e[k->i] : dflt;
  case T_MAP: { V *f = hm_find(c, k); return f ? cdr(f) : dflt; }
  case T_SET: return hm_find(c, k) ? k : dflt;
  case T_CONS: case T_NIL:
    if (k->t != T_INT) die("get: list index must be an integer");
    for (long i = k->i; iscons(c); c = cdr(c), i--) if (!i) return car(c);
    return dflt;
  }
  die("get: %s is not a collection", tname(c));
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
