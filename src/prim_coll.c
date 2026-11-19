/* Primitive operations on lists, vectors, sets and maps; all return new
 * values. Functions built from these (foldr, reverse, keys, ...) are in
 * lib/core.tl. */
#include "tau.h"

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
  for (long i = lo; step > 0 ? i < hi : i > hi; i += step) t = push(t, num(i));
  return head;
}

/* ---------- access ---------- */
PRIM(p_count) {
  V *x = arg(&a, "count");
  if (x->t == T_VEC || x->t == T_SET || x->t == T_MAP) return num(x->vec.n);
  if (x->t == T_STR) return num((long)strlen(x->str));
  long n = 0;
  for (; iscons(x); x = cdr(x)) n++;
  return num(n);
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
 * Being C, these add no bindings: a callback sees exactly the environment of
 * whoever called them. lib/core.tl builds foldr, reverse, ... on them, so its
 * callbacks can safely use the library function's own locals.
 * map and filter keep the shape of their (first) collection: a list stays a
 * list, a vector a vector, a set a set. A map is traversed as [k v] entries;
 * filter on a map returns a map, map on a map returns a list. */
PRIM(p_map) { /* (map f coll ...) : stops at the shortest */
  V *f = arg(&a, "map"), *first = arg(&a, "map");
  V *seqs = cons(seq(first), NIL), **st = &cdr(seqs);
  for (; iscons(a); a = cdr(a)) st = push(st, seq(car(a)));
  V *head = NIL, **t = &head;
  for (;;) {
    V *args = NIL, **at = &args;
    for (V *s = seqs; iscons(s); s = cdr(s)) {
      if (!iscons(car(s))) return from_list(first->t == T_MAP ? T_CONS : first->t, head);
      at = push(at, car(car(s)));
      car(s) = cdr(car(s)); /* seqs is a private scratch list */
    }
    t = push(t, apply(f, args, env));
  }
}
PRIM(p_filter) { /* (filter pred coll) */
  V *f = arg(&a, "filter"), *c = arg(&a, "filter"), *head = NIL, **t = &head;
  for (V *l = seq(c); iscons(l); l = cdr(l))
    if (apply(f, cons(car(l), NIL), env) != NIL) t = push(t, car(l));
  return from_list(c->t, head);
}
/* (foldl f acc coll) = (f (f (f acc x1) x2) x3) */
PRIM(p_foldl) {
  V *f = arg(&a, "foldl"), *acc = arg(&a, "foldl");
  for (V *l = seq(arg(&a, "foldl")); iscons(l); l = cdr(l)) acc = apply(f, list2(acc, car(l)), env);
  return acc;
}


void init_prim_coll(void) {
  defprim("cons", p_cons); defprim("car", p_car); defprim("cdr", p_cdr);
  defprim("count", p_count); defprim("get", p_get); defprim("contains?", p_contains);
  defprim("seq", p_seq);
  defprim("assoc", p_assoc); defprim("dissoc", p_dissoc); defprim("disj", p_dissoc);
  defprim("conj", p_conj); defprim("range", p_range);
  defprim("map", p_map); defprim("filter", p_filter); defprim("foldl", p_foldl);
}
