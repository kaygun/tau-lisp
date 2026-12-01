/* Primitive operations on lists, vectors, sets and maps; all return new
 * values. Functions built from these (foldr, reverse, keys, ...) are in
 * lib/core.tl. */
#include "tau_internal.h"

#include <limits.h>
#include <string.h>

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
  int copied = 0;
  while (iscons(a)) {
    V *k = arg(&a, "assoc"), *v = arg(&a, "assoc");
    if (c->t == T_MAP) c = map_put(c, k, v);
    else if (c->t != T_VEC) die("assoc: %s is not a map or vector", tname(c));
    else if (k->t != T_INT || k->i < 0 || k->i > c->vec.n) die("assoc: index out of range");
    else if (k->i == c->vec.n) c = vec_push(c, v);
    else {
      /* Once copied, every intermediate version is private to this call. */
      if (!copied) {
        c = vec_suffix(c, 0);
        copied = 1;
      }
      c->vec.e[k->i] = v;
    }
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
  for (V *p = *a; iscons(p); p = cdr(p)) {
    if (car(p)->t != T_SYM || strcmp(car(p)->sym.name, ":type")) continue;
    if (!iscons(cdr(p))) die("%s: :type needs a value", who);
    V *t = car(cdr(p));
    const char *n = iskw(t) ? t->sym.name + 1 : "";
    /* apply can pass a caller-owned list. Copy the prefix before the option. */
    V *args = NIL, **tail = &args;
    for (V *l = *a; l != p; l = cdr(l)) tail = push(tail, car(l));
    *tail = cdr(cdr(p));
    *a = args;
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
  V *head = NIL, **tail = &head;
  CollIter input = coll_iter(first);
  if (!iscons(a)) {
    if (out == T_VEC) {
      V *r = coll(T_VEC, coll_vector_size(&input));
      for (int i = 0; i < r->vec.n; i++) r->vec.e[i] = apply1(f, coll_next(&input));
      return r;
    }
    for (V *x; (x = coll_next(&input));) tail = push(tail, apply1(f, x));
    return from_list(out, head);
  }

  size_t n = (size_t)list_length(a) + 1;
  CollIter *inputs = GC_MALLOC(n * sizeof(*inputs));
  inputs[0] = input;
  for (size_t i = 1; i < n; i++, a = cdr(a)) inputs[i] = coll_iter(car(a));
  for (;;) {
    V *args = NIL, **at = &args;
    for (size_t i = 0; i < n; i++) {
      V *x = coll_next(&inputs[i]);
      if (!x) return from_list(out, head);
      at = push(at, x);
    }
    tail = push(tail, apply(f, args));
  }
}

PRIM(p_filter) { /* (filter pred coll [:type t]) */
  V *f = arg(&a, "filter");
  int out = result_type(&a, -1, "filter");
  V *c = arg(&a, "filter");
  if (out < 0) out = c->t;
  CollIter input = coll_iter(c);
  if (c->t == T_VEC && out == T_VEC) {
    V *r = coll(T_VEC, 0);
    for (V *x; (x = coll_next(&input));)
      if (apply1(f, x) != NIL) r = vec_push(r, x);
    return r;
  }
  V *head = NIL, **tail = &head;
  for (V *x; (x = coll_next(&input));)
    if (apply1(f, x) != NIL) tail = push(tail, x);
  return from_list(out, head);
}

/* (foldl f acc coll) = (f (f (f acc x1) x2) x3) */
PRIM(p_foldl) {
  V *f = arg(&a, "foldl"), *acc = arg(&a, "foldl"), *c = arg(&a, "foldl");
  CollIter input = coll_iter(c);
  for (V *x; (x = coll_next(&input));) acc = apply2(f, acc, x);
  return acc;
}

PRIM(p_position) {
  V *predicate = arg(&a, "%position");
  CollIter input = coll_iter(arg(&a, "%position"));
  long index = 0;
  for (V *x; (x = coll_next(&input)); index++) {
    if (apply1(predicate, x) == NIL) continue;
    V *match = coll(T_VEC, 2);
    match->vec.e[0] = num(index);
    match->vec.e[1] = x;
    return match;
  }
  if (input.list && input.list != NIL)
    die("car: %s is not a list", tname(input.list));
  return NIL;
}

void init_prim_coll(void) {
  defprim("cons", p_cons); defprim("car", p_car); defprim("cdr", p_cdr);
  defprim("count", p_count); defprim("get", p_get); defprim("contains?", p_contains);
  defprim("seq", p_seq);
  defprim("assoc", p_assoc); defprim("dissoc", p_dissoc); defprim("disj", p_dissoc);
  defprim("conj", p_conj); defprim("range", p_range);
  defprim("map", p_map); defprim("filter", p_filter); defprim("foldl", p_foldl);
  defprim("%position", p_position);
}
