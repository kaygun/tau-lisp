/* Persistent vectors and operations shared by collection types. */
#include "tau_internal.h"

#include <limits.h>
#include <string.h>

static V *vec_cap(int n, int cap) {
  V *v = mk(T_VEC);
  v->vec.n = n;
  v->vec.cap = cap;
  v->vec.e = GC_MALLOC(sizeof(V *) * (size_t)cap);
  v->vec.used = GC_MALLOC_ATOMIC(sizeof(int));
  *v->vec.used = n;
  return v;
}
/* a vector of n (unfilled) slots, or an empty set or map (n must be 0) */
V *coll(int t, int n) {
  if (t == T_VEC) return vec_cap(n, n < 4 ? 4 : n);
  return mk(t); /* hash trie: root NULL, count 0 */
}

/* ---------- persistent vectors (maps and sets live in hamt.c) ---------- */
V *vec_suffix(V *v, int start) {
  int n = v->vec.n - start;
  V *r = coll(T_VEC, n);
  memcpy(r->vec.e, v->vec.e + start, sizeof(V *) * (size_t)n);
  return r;
}
/* append in place when this version owns the end of the shared buffer,
 * otherwise into a buffer of double size */
V *vec_push(V *v, V *x) {
  int n = v->vec.n;
  if (n == INT_MAX) die("vector is too large");
  V *r;
  if (*v->vec.used == n && n < v->vec.cap) {
    r = mk(T_VEC);
    r->vec = v->vec;
  } else {
    int cap = n <= (INT_MAX - 4) / 2 ? 2 * n + 4 : INT_MAX;
    r = vec_cap(n, cap);
    memcpy(r->vec.e, v->vec.e, sizeof(V *) * (size_t)n);
  }
  r->vec.e[n] = x;
  r->vec.n = n + 1;
  *r->vec.used = n + 1;
  return r;
}

V *coll_get(V *c, V *k, V *dflt) {
  switch (c->t) {
  case T_VEC: case T_CONS: case T_NIL:
    if (k->t == T_BIG) return dflt; /* far outside any vector */
    if (k->t != T_INT)
      die("get: %s index must be an integer, got %s", c->t == T_VEC ? "vector" : "list", tname(k));
    if (k->i < 0) return dflt;
    if (c->t == T_VEC) return k->i < c->vec.n ? c->vec.e[k->i] : dflt;
    for (long i = k->i; iscons(c); c = cdr(c), i--) if (!i) return car(c);
    return dflt;
  case T_MAP: { V *f = hm_find(c, k); return f ? cdr(f) : dflt; }
  case T_SET: return hm_find(c, k) ? k : dflt;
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
static V *vec_from_iter(CollIter input) {
  V *v = coll(T_VEC, coll_vector_size(&input));
  for (int i = 0; i < v->vec.n; i++) v->vec.e[i] = coll_next(&input);
  return v;
}

V *from_list(int t, V *list) {
  if (t == T_VEC) return vec_from_iter((CollIter){.list = list});
  if (t != T_SET && t != T_MAP) return list;
  V *r = coll(t, 0);
  for (; iscons(list); list = cdr(list)) r = coll_conj(r, car(list));
  return r;
}
CollIter coll_iter(V *c) {
  switch (c->t) {
  case T_NIL: case T_CONS: return (CollIter){.list = c};
  case T_VEC: case T_SET: case T_MAP:
    return (CollIter){.items = entries(c), .remaining = c->vec.n, .pairs = c->t == T_MAP};
  default: die("seq: %s is not a collection", tname(c));
  }
}

int coll_vector_size(const CollIter *it) {
  long n = coll_iter_size(it);
  if (n > INT_MAX) die("vector is too large");
  return (int)n;
}

V *vec_copy(V *c) {
  if (c->t == T_VEC) return vec_suffix(c, 0);
  return vec_from_iter(coll_iter(c));
}

V *vec_from_bytes(const unsigned char *bytes, int len) {
  V *v = coll(T_VEC, len);
  for (int i = 0; i < len; i++) v->vec.e[i] = num(bytes[i]);
  return v;
}

/* Any collection as a list, preserving the tail when c is already a list. */
V *seq(V *c) {
  if (c->t == T_NIL || iscons(c)) return c;
  V *head = NIL, **tail = &head;
  CollIter it = coll_iter(c);
  for (V *x; (x = coll_next(&it));) tail = push(tail, x);
  return head;
}
