/* Lists, vectors, sets and maps; all operations return new values.
 * map and filter keep the shape of their (first) collection: a list stays a
 * list, a vector a vector, a set a set. A map is traversed as [k v] entries;
 * filter on a map returns a map, map on a map returns a list. */
#include "tau.h"

#include <string.h>

/* list: prepend; vector: append; set: add; map: add a [k v] entry */
static V *conj1(V *c, V *x) {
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
/* a collection of type t holding the elements of list, in order */
static V *from_list(int t, V *list) {
  if (t != T_VEC && t != T_SET && t != T_MAP) return list;
  V *r = coll(t, 0);
  for (; iscons(list); list = cdr(list)) r = conj1(r, car(list));
  return r;
}

/* ---------- lists ---------- */
PRIM(p_cons) { V *x = arg(&a, "cons"); return cons(x, arg(&a, "cons")); }
PRIM(p_list) { return a; }
static V *list_part(V *a, int tail, const char *who) {
  V *x = arg(&a, who);
  if (x == NIL) return NIL;
  if (!iscons(x)) die("%s: %s is not a list", who, tname(x));
  return tail ? cdr(x) : car(x);
}
PRIM(p_car) { return list_part(a, 0, "car"); }
PRIM(p_cdr) { return list_part(a, 1, "cdr"); }
PRIM(p_reverse) {
  V *r = NIL;
  for (V *l = seq(arg(&a, "reverse")); iscons(l); l = cdr(l)) r = cons(car(l), r);
  return r;
}
PRIM(p_range) { /* (range end) | (range start end [step]) */
  long lo = 0, hi = iarg(&a, "range"), step = 1;
  if (a != NIL) { lo = hi; hi = iarg(&a, "range"); if (a != NIL) step = iarg(&a, "range"); }
  if (step == 0) die("range: step must not be zero");
  V *head = NIL, **t = &head;
  for (long i = lo; step > 0 ? i < hi : i > hi; i += step) t = push(t, num(i));
  return head;
}

/* ---------- constructors ---------- */
PRIM(p_vector) { return from_list(T_VEC, a); }
PRIM(p_hashset) { return from_list(T_SET, a); }
PRIM(p_hashmap) {
  V *m = coll(T_MAP, 0);
  while (iscons(a)) { V *k = arg(&a, "hash-map"); m = map_put(m, k, arg(&a, "hash-map")); }
  return m;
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
static V *keys_or_vals(V *a, int off, const char *who) {
  V *m = arg(&a, who);
  if (m->t != T_MAP) die("%s: not a map", who);
  V *h = NIL, **t = &h, **e = entries(m);
  for (int i = 0; i < m->vec.n; i++) t = push(t, e[2 * i + off]);
  return h;
}
PRIM(p_keys) { return keys_or_vals(a, 0, "keys"); }
PRIM(p_vals) { return keys_or_vals(a, 1, "vals"); }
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
  for (; iscons(a); a = cdr(a)) c = conj1(c, car(a));
  return c;
}

/* ---------- higher-order: callbacks run in the caller's environment ---------- */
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
PRIM(p_foldl) { /* (foldl f init coll) = (f (f (f init x1) x2) x3) */
  V *f = arg(&a, "foldl"), *acc = arg(&a, "foldl");
  for (V *l = seq(arg(&a, "foldl")); iscons(l); l = cdr(l)) acc = apply(f, list2(acc, car(l)), env);
  return acc;
}
PRIM(p_foldr) { /* (foldr f init coll) = (f x1 (f x2 (f x3 init))) */
  V *f = arg(&a, "foldr"), *acc = arg(&a, "foldr"), *rev = NIL;
  for (V *l = seq(arg(&a, "foldr")); iscons(l); l = cdr(l)) rev = cons(car(l), rev);
  for (; iscons(rev); rev = cdr(rev)) acc = apply(f, list2(car(rev), acc), env);
  return acc;
}

void init_prim_coll(void) {
  defprim("cons", p_cons); defprim("car", p_car); defprim("cdr", p_cdr);
  defprim("list", p_list); defprim("reverse", p_reverse); defprim("range", p_range);
  defprim("vector", p_vector); defprim("hash-set", p_hashset); defprim("hash-map", p_hashmap);
  defprim("count", p_count); defprim("get", p_get); defprim("contains?", p_contains);
  defprim("keys", p_keys); defprim("vals", p_vals); defprim("seq", p_seq);
  defprim("assoc", p_assoc); defprim("dissoc", p_dissoc); defprim("disj", p_dissoc);
  defprim("conj", p_conj);
  defprim("map", p_map); defprim("filter", p_filter);
  defprim("foldl", p_foldl); defprim("foldr", p_foldr);
}
