/* Value ordering and stable sort. */
#include "tau_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- ordering ----------
 * Compare ordered collections lexicographically, and sets/maps after sorting
 * their contents. Opaque values use their address as a final in-process order. */
static int compare(V *x, V *y);
static int cmp_values(const void *a, const void *b) {
  return compare(*(V *const *)a, *(V *const *)b);
}
static int cmp_ptr(V *x, V *y) {
  uintptr_t a = (uintptr_t)x, b = (uintptr_t)y;
  return (a > b) - (a < b);
}
/* the elements of a set, or the keys of a map, in compare's order */
static V **sorted_keys(V *c) {
  size_t n = (size_t)c->vec.n, w = c->t == T_MAP ? 2 : 1;
  V **e = entries(c), **k = GC_MALLOC(sizeof(V *) * n);
  for (size_t i = 0; i < n; i++) k[i] = e[w * i];
  qsort(k, n, sizeof(V *), cmp_values);
  return k;
}
/* Both kinds of integer have one place in the order of types. */
static int type_rank(V *x) { return x->t == T_BIG ? T_INT : x->t; }
static int compare_in(V *x, V *y) {
  if (isnum(x) && isnum(y)) {
    if (x->t == T_INT && y->t == T_INT) return cmp_long(x->i, y->i);
    int xnan = x->t == T_FLT && isnan(x->d), ynan = y->t == T_FLT && isnan(y->d);
    if (xnan || ynan) return xnan - ynan;  /* NaN sorts after every other number */
    int c = num_cmp(x, y);
    return c ? c : cmp_long(x->t == T_FLT, y->t == T_FLT); /* ties: an int before a float */
  }
  if (x->t != y->t) return cmp_long(type_rank(x), type_rank(y));
  switch (x->t) {
  case T_STR: return cmp_long(strcmp(x->str, y->str), 0);
  case T_SYM: return cmp_long(strcmp(x->sym.name, y->sym.name), 0);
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
    return cmp_long(x->vec.n, y->vec.n);
  }
  case T_SET: case T_MAP: { /* sorted elements (map keys), then each key's values */
    long n = x->vec.n, m = y->vec.n;
    if (!n || !m) return cmp_long(n, m);
    if (equal(x, y)) return 0;
    V **a = sorted_keys(x), **b = sorted_keys(y);
    for (long i = 0; i < n && i < m; i++) {
      int c = compare(a[i], b[i]);
      if (!c && x->t == T_MAP) c = compare(coll_get(x, a[i], NIL), coll_get(y, b[i], NIL));
      if (c) return c;
    }
    return cmp_long(n, m);
  }
  case T_NIL: case T_TRUE: return 0;
  default: return cmp_ptr(x, y);
  }
}
static int compare(V *x, V *y) {
  if (!iscoll(x)) return compare_in(x, y);
  descend();
  int r = compare_in(x, y);
  value_depth--;
  return r;
}
PRIM(p_compare) { V *x = arg(&a, "compare"); return num(compare(x, arg(&a, "compare"))); }

/* (%sort coll [less]): a stable merge sort into a list; less is a function
 * of two values, true when the first goes before the second. Pass it through
 * recursion so a nested sort or a caught callback error cannot leak state. */
static int before(V *less, V *x, V *y) { /* does y go strictly before x? */
  return less ? apply2(less, y, x) != NIL : compare(y, x) < 0;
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
static int ordered(V **e, long n) {
  for (long i = 1; i < n; i++)
    if (compare(e[i - 1], e[i]) > 0) return 0;
  return 1;
}
PRIM(p_sort) {
  V *c = arg(&a, "sort");
  V *less = iscons(a) ? car(a) : NULL;
  CollIter input = coll_iter(c);
  long n = coll_iter_size(&input);
  if (!n) return NIL;
  if (n == 1) return cons(coll_next(&input), NIL);
  size_t bytes = sizeof(V *) * (size_t)n;
  V **e = GC_MALLOC(bytes), *head = NIL, **t = &head;
  if (c->t == T_VEC) memcpy(e, c->vec.e, bytes);
  else for (long i = 0; i < n; i++) e[i] = coll_next(&input);
  /* Custom comparators still receive the same calls in the same order. */
  if (less || !ordered(e, n)) msort(e, GC_MALLOC(bytes), n, less);
  for (long i = 0; i < n; i++) t = push(t, e[i]);
  return head;
}

void init_prim_order(void) {
  defprim("compare", p_compare);
  defprim("%sort", p_sort);
}
