/* Primitive operations on lists, vectors, sets and maps; all return new
 * values. Functions built from these (foldr, reverse, keys, ...) are in
 * lib/core.tl. */
#include "tau.h"

#include <limits.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

/* ---------- lists ---------- */
PRIM(p_cons) { V *x = arg(&a, "cons"); return cons(x, arg(&a, "cons")); }
static V *list_part(V *a, int tail, const char *who) {
  V *x = arg(&a, who);
  if (x == NIL) return NIL;
  if (!iscons(x)) die("%s: %s is not a list", who, tname(x));
  return tail ? cdr(x) : car(x);
}
PRIM(p_car) { return list_part(a, 0, "car"); }
PRIM(p_cdr) { return list_part(a, 1, "cdr"); }
PRIM(p_range) { /* (range end) | (range start end [step]) */
  long lo = 0, hi = iarg(&a, "range"), step = 1;
  if (a != NIL) { lo = hi; hi = iarg(&a, "range"); if (a != NIL) step = iarg(&a, "range"); }
  if (step == 0) die("range: step must not be zero");
  V *head = NIL, **t = &head;
  for (long i = lo; step > 0 ? i < hi : i > hi;) {
    t = push(t, num(i));
    if ((step > 0 && i > LONG_MAX - step) || (step < 0 && i < LONG_MIN - step)) break;
    i += step;
  }
  return head;
}

/* ---------- access ---------- */
PRIM(p_count) {
  V *x = arg(&a, "count");
  if (x->t == T_VEC || x->t == T_SET || x->t == T_MAP) return num(x->vec.n);
  if (x->t == T_STR) return num((long)strlen(x->str));
  return num(list_length(x));
}
PRIM(p_get) { /* (get coll key [default]) */
  V *c = arg(&a, "get"), *k = arg(&a, "get");
  return coll_get(c, k, iscons(a) ? car(a) : NIL);
}
PRIM(p_contains) {
  V *c = arg(&a, "contains?"), *k = arg(&a, "contains?");
  if (c->t == T_VEC) return boolv(k->t == T_INT && k->i >= 0 && k->i < c->vec.n);
  if (c->t == T_MAP || c->t == T_SET) return boolv(hm_find(c, k) != NULL);
  die("contains?: %s is not a vector, set or map", tname(c));
}
PRIM(p_seq) { return seq(arg(&a, "seq")); }

/* ---------- updates ---------- */
PRIM(p_assoc) { /* (assoc coll k v ...) */
  V *c = arg(&a, "assoc");
  while (iscons(a)) {
    V *k = arg(&a, "assoc"), *v = arg(&a, "assoc");
    if (c->t == T_MAP) c = map_put(c, k, v);
    else if (c->t != T_VEC) die("assoc: %s is not a map or vector", tname(c));
    else if (k->t != T_INT || k->i < 0 || k->i > c->vec.n) die("assoc: index out of range");
    else if (k->i == c->vec.n) c = vec_push(c, v);
    else { c = vcopy(c, c->vec.n); c->vec.e[k->i] = v; }
  }
  return c;
}
PRIM(p_dissoc) { /* (dissoc map k ...) / (disj set x ...) */
  V *c = arg(&a, "dissoc");
  if (c->t != T_MAP && c->t != T_SET) die("dissoc: %s is not a map or set", tname(c));
  for (; iscons(a); a = cdr(a)) c = map_del(c, car(a));
  return c;
}
PRIM(p_conj) {
  V *c = arg(&a, "conj");
  for (; iscons(a); a = cdr(a)) c = coll_conj(c, car(a));
  return c;
}

/* ---------- higher-order ----------
 * map and filter keep the shape of their (first) collection: a list stays a
 * list, a vector a vector, a set a set. A map is traversed as [k v] entries;
 * filter on a map returns a map, map on a map returns a list. */
/* An optional `:type t` among the arguments picks the result's type: :list,
 * :vector, :set or :map. It is
 * removed from *a; the result is the type, or dflt without the option.
 * Collections are never keywords, so the option cannot be mistaken for one. */
static int result_type(V **a, int dflt, const char *who) {
  for (V **p = a; iscons(*p); p = &cdr(*p)) {
    if (car(*p)->t != T_SYM || strcmp(car(*p)->sym.name, ":type")) continue;
    if (!iscons(cdr(*p))) die("%s: :type needs a value", who);
    V *t = car(cdr(*p));
    const char *n = iskw(t) ? t->sym.name + 1 : "";
    *p = cdr(cdr(*p));
    if (!strcmp(n, "list")) return T_CONS;
    if (!strcmp(n, "vector")) return T_VEC;
    if (!strcmp(n, "set")) return T_SET;
    if (!strcmp(n, "map")) return T_MAP;
    die("%s: :type must be :list, :vector, :set or :map, got %s", who, vstr(t));
  }
  return dflt;
}

PRIM(p_map) { /* (map f coll ... [:type t]) : stops at the shortest */
  V *f = arg(&a, "map");
  int out = result_type(&a, -1, "map");
  V *first = arg(&a, "map");
  if (out < 0) out = first->t == T_MAP ? T_CONS : first->t;
  V *seqs = cons(seq(first), NIL), **st = &cdr(seqs);
  for (; iscons(a); a = cdr(a)) st = push(st, seq(car(a)));
  V *head = NIL, **t = &head;
  for (;;) {
    V *args = NIL, **at = &args;
    for (V *s = seqs; iscons(s); s = cdr(s)) {
      if (!iscons(car(s))) return from_list(out, head);
      at = push(at, car(car(s)));
      car(s) = cdr(car(s)); /* seqs is a private scratch list */
    }
    t = push(t, apply(f, args));
  }
}
PRIM(p_filter) { /* (filter pred coll [:type t]) */
  V *f = arg(&a, "filter");
  int out = result_type(&a, -1, "filter");
  V *c = arg(&a, "filter"), *head = NIL, **t = &head;
  for (V *l = seq(c); iscons(l); l = cdr(l))
    if (apply(f, cons(car(l), NIL)) != NIL) t = push(t, car(l));
  return from_list(out < 0 ? c->t : out, head);
}
/* (foldl f acc coll) = (f (f (f acc x1) x2) x3) */
PRIM(p_foldl) {
  V *f = arg(&a, "foldl"), *acc = arg(&a, "foldl");
  for (V *l = seq(arg(&a, "foldl")); iscons(l); l = cdr(l)) acc = apply(f, list2(acc, car(l)));
  return acc;
}


/* ---------- ordering ----------
 * Compare ordered collections lexicographically, and sets/maps after sorting
 * their contents. Opaque values use their address as a final in-process order. */
static int compare(V *x, V *y);
static int cmp_values(const void *a, const void *b) {
  return compare(*(V *const *)a, *(V *const *)b);
}
static int cmp_int(long x, long y) { return (x > y) - (x < y); }
static int cmp_ptr(V *x, V *y) {
  uintptr_t a = (uintptr_t)x, b = (uintptr_t)y;
  return (a > b) - (a < b);
}
/* the elements of a set, or the keys of a map, in compare's order */
static V **sorted_keys(V *c) {
  size_t n = (size_t)c->vec.n, w = c->t == T_MAP ? 2 : 1;
  V **e = entries(c), **k = GC_MALLOC(sizeof(V *) * n + 1);
  for (size_t i = 0; i < n; i++) k[i] = e[w * i];
  qsort(k, n, sizeof(V *), cmp_values);
  return k;
}
static int compare(V *x, V *y) {
  if (isnum(x) && isnum(y)) {
    if (x->t == T_INT && y->t == T_INT) return cmp_int(x->i, y->i);
    if (isint(x) && isint(y)) return num_cmp(x, y);
    if (x->t == T_BIG || y->t == T_BIG) { /* a big integer and a float */
      V *f = x->t == T_FLT ? x : y;
      if (isnan(f->d)) return f == x ? 1 : -1;
      int c = num_cmp(x, y);
      return c ? c : cmp_int(x->t == T_FLT, y->t == T_FLT);
    }
    long double p = x->t == T_FLT ? (long double)x->d : (long double)x->i;
    long double q = y->t == T_FLT ? (long double)y->d : (long double)y->i;
    if (isnan(p)) return isnan(q) ? 0 : 1;
    if (isnan(q)) return -1;
    int c = (p > q) - (p < q);
    return c ? c : cmp_int(x->t, y->t); /* deterministic ties between int and float */
  }
  if (x->t != y->t) return (x->t > y->t) - (x->t < y->t);
  switch (x->t) {
  case T_STR: return cmp_int(strcmp(x->str, y->str), 0);
  case T_SYM: return cmp_int(strcmp(x->sym.name, y->sym.name), 0);
  case T_CONS: {
    V *a = x, *b = y;
    while (iscons(a) && iscons(b)) {
      int c = compare(car(a), car(b));
      if (c) return c;
      a = cdr(a); b = cdr(b);
    }
    if (iscons(a) || iscons(b)) return iscons(a) - iscons(b);
    return compare(a, b); /* dotted tails are values too */
  }
  case T_VEC: {
    int n = x->vec.n < y->vec.n ? x->vec.n : y->vec.n;
    for (int i = 0; i < n; i++) {
      int c = compare(x->vec.e[i], y->vec.e[i]);
      if (c) return c;
    }
    return cmp_int(x->vec.n, y->vec.n);
  }
  case T_SET: case T_MAP: { /* sorted elements (map keys), then each key's values */
    if (equal(x, y)) return 0;
    long n = x->vec.n, m = y->vec.n;
    V **a = sorted_keys(x), **b = sorted_keys(y);
    for (long i = 0; i < n && i < m; i++) {
      int c = compare(a[i], b[i]);
      if (!c && x->t == T_MAP) c = compare(coll_get(x, a[i], NIL), coll_get(y, b[i], NIL));
      if (c) return c;
    }
    return cmp_int(n, m);
  }
  case T_NIL: case T_TRUE: return 0;
  default: return cmp_ptr(x, y);
  }
}
PRIM(p_compare) { V *x = arg(&a, "compare"); return num(compare(x, arg(&a, "compare"))); }

/* (%sort coll [less]): a stable merge sort into a list; less is a function
 * of two values, true when the first goes before the second. Pass it through
 * recursion so a nested sort or a caught callback error cannot leak state. */
static int before(V *less, V *x, V *y) { /* does y go strictly before x? */
  return less ? apply(less, list2(y, x)) != NIL : compare(y, x) < 0;
}
static void msort(V **e, V **tmp, long n, V *less) {
  if (n < 2) return;
  long h = n / 2;
  msort(e, tmp, h, less);
  msort(e + h, tmp, n - h, less);
  long i = 0, j = h, k = 0;
  while (i < h && j < n) tmp[k++] = before(less, e[i], e[j]) ? e[j++] : e[i++];
  while (i < h) tmp[k++] = e[i++];
  while (j < n) tmp[k++] = e[j++];
  memcpy(e, tmp, sizeof(V *) * (size_t)n);
}
PRIM(p_sort) {
  V *l = seq(arg(&a, "sort"));
  V *less = iscons(a) ? car(a) : NULL;
  long n = list_length(l);
  V **e = GC_MALLOC(sizeof(V *) * (size_t)(2 * n + 1)), *head = NIL, **t = &head;
  for (long i = 0; iscons(l); l = cdr(l), i++) e[i] = car(l);
  msort(e, e + n, n, less);
  for (long i = 0; i < n; i++) t = push(t, e[i]);
  return head;
}

void init_prim_coll(void) {
  defprim("compare", p_compare); defprim("%sort", p_sort);
  defprim("cons", p_cons); defprim("car", p_car); defprim("cdr", p_cdr);
  defprim("count", p_count); defprim("get", p_get); defprim("contains?", p_contains);
  defprim("seq", p_seq);
  defprim("assoc", p_assoc); defprim("dissoc", p_dissoc); defprim("disj", p_dissoc);
  defprim("conj", p_conj); defprim("range", p_range);
  defprim("map", p_map); defprim("filter", p_filter); defprim("foldl", p_foldl);
}
