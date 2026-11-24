/* Persistent hash tries for maps and sets.
 *
 * A trie node is a fixed array of 16 slots, indexed by 4 bits of a 64-bit
 * hash per level, so there are at most 16 levels. A slot holds nothing, an
 * entry (key . value) cons cell (sets store (key . key)), or a child node.
 * At the last level, slots hold lists of entries instead, which absorbs full
 * 64-bit hash collisions. Updates copy only the nodes on the path to the key.
 * Deletion removes nodes that become empty, but does not collapse nodes that
 * are left with a single entry. */
#include "tau_internal.h"

#include <string.h>

enum { BITS = 4, WIDTH = 1 << BITS, LAST = 64 / BITS - 1 };

/* ---------- hashing, consistent with equal() ---------- */
static uint64_t mix(uint64_t x) { /* splitmix64 finalizer */
  x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ULL;
  x ^= x >> 27; x *= 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

static uint64_t hash(V *x) {
  switch (x->t) {
  case T_INT: return mix((uint64_t)x->i);
  case T_BIG: {
    uint64_t h = (uint64_t)mpz_sgn(x->z);
    for (size_t i = 0; i < mpz_size(x->z); i++) h = mix(h ^ (uint64_t)mpz_getlimbn(x->z, (mp_size_t)i));
    return h;
  }
  case T_FLT: {
    double d = x->d == 0 ? 0 : x->d; /* 0.0 and -0.0 are equal */
    uint64_t b;
    memcpy(&b, &d, sizeof b);
    return mix(b ^ 0x5bd1e995);
  }
  case T_STR: case T_SYM: { /* by name, so hash order is the same on every run */
    uint64_t h = 1469598103934665603ULL ^ (uint64_t)x->t; /* FNV-1a */
    for (const char *p = x->t == T_STR ? x->str : x->sym.name; *p; p++)
      h = (h ^ (unsigned char)*p) * 1099511628211ULL;
    return mix(h);
  }
  case T_CONS: {
    uint64_t h = 7;
    for (; iscons(x); x = cdr(x)) h = mix(h * 31 + hash(car(x)));
    return mix(h * 31 + hash(x));
  }
  case T_VEC: {
    uint64_t h = 11;
    for (int i = 0; i < x->vec.n; i++) h = mix(h * 31 + hash(x->vec.e[i]));
    return h;
  }
  case T_SET: case T_MAP: { /* order-independent: sum of entry hashes */
    V **e = entries(x);
    uint64_t h = (uint64_t)x->t;
    for (int i = 0; i < x->vec.n; i++)
      h += x->t == T_MAP ? mix(hash(e[2 * i]) * 31 + hash(e[2 * i + 1])) : hash(e[i]);
    return mix(h);
  }
  default: return mix((uint64_t)(uintptr_t)x + (uint64_t)x->t); /* identity */
  }
}

/* ---------- nodes ---------- */
/* Single-allocation trie node: shares the (t, lit) prefix with struct tau_val
 * so slot type checks (s->t == T_NODE) work without a second allocation. */
typedef struct {
  int t;
  int lit;
  V *k[WIDTH];
} HNode;

static inline HNode *as_node(V *v) { return (HNode *)v; }

static V *node(V *from) {
  HNode *n = GC_MALLOC(sizeof(HNode));
  n->t = T_NODE;
  if (from) memcpy(n->k, as_node(from)->k, WIDTH * sizeof(V *));
  return (V *)n;
}
static int slot(uint64_t h, int d) { return (int)(h >> (BITS * d)) & (WIDTH - 1); }

/* the entry for key k, or NULL */
V *hm_find(V *c, V *k) {
  V *n = c->vec.root;
  if (!n) return NULL;
  uint64_t h = hash(k);
  for (int d = 0; n; d++) {
    V *s = as_node(n)->k[slot(h, d)];
    if (!s) return NULL;
    if (d == LAST) {
      for (; iscons(s); s = cdr(s)) if (equal(car(car(s)), k)) return car(s);
      return NULL;
    }
    if (s->t != T_NODE) return equal(car(s), k) ? s : NULL;
    n = s;
  }
  return NULL;
}

/* Put entry e = (key . value) below node n (NULL means empty) at depth d.
 * *st reports 1 if the key was added, 0 if its entry was replaced, or -1 if it
 * was already present and keep is set; then n is returned unchanged. */
static V *ins(V *n, int d, uint64_t h, V *e, int keep, int *st) {
  int i = slot(h, d);
  V *s = n ? as_node(n)->k[i] : NULL, *ns;
  if (d == LAST) { /* collision list: replace in place of the old entry, or prepend */
    ns = NIL;
    *st = 1;
    for (; s && iscons(s); s = cdr(s)) {
      if (!equal(car(car(s)), car(e))) { ns = cons(car(s), ns); continue; }
      if (keep) { *st = -1; return n; }
      ns = cons(e, ns);
      *st = 0;
    }
    if (*st == 1) ns = cons(e, ns);
  } else if (!s) {
    ns = e;
    *st = 1;
  } else if (s->t == T_NODE) {
    ns = ins(s, d + 1, h, e, keep, st);
    if (*st < 0) return n;
  } else if (equal(car(s), car(e))) {
    if (keep) { *st = -1; return n; }
    ns = e;
    *st = 0;
  } else { /* two keys share this slot: push both one level down */
    int ignore;
    ns = ins(ins(NULL, d + 1, hash(car(s)), s, 0, &ignore), d + 1, h, e, keep, st);
  }
  V *r = node(n);
  as_node(r)->k[i] = ns;
  return r;
}

/* remove key k below node n; returns the new node, or NULL if it is empty */
static V *del(V *n, int d, uint64_t h, V *k, int *removed) {
  int i = slot(h, d);
  V *s = as_node(n)->k[i], *ns = NULL;
  if (!s) return n;
  if (d == LAST) {
    V *out = NIL;
    for (; iscons(s); s = cdr(s))
      if (equal(car(car(s)), k)) *removed = 1;
      else out = cons(car(s), out);
    ns = out == NIL ? NULL : out;
  } else if (s->t == T_NODE) {
    ns = del(s, d + 1, h, k, removed);
  } else if (equal(car(s), k)) {
    *removed = 1;
  }
  if (!*removed) return n;
  V *r = node(n);
  as_node(r)->k[i] = ns;
  for (int j = 0; j < WIDTH; j++) if (as_node(r)->k[j]) return r;
  return NULL;
}

static V *with_root(V *c, V *root, int n) {
  V *r = mk(c->t);
  r->vec.root = root;
  r->vec.n = n;
  return r;
}

static V *put(V *c, V *k, V *v, int keep) {
  int st;
  V *root = ins(c->vec.root, 0, hash(k), cons(k, v), keep, &st);
  return st < 0 ? c : with_root(c, root, c->vec.n + st);
}
V *map_put(V *m, V *k, V *v) { return put(m, k, v, 0); }
V *set_add(V *s, V *x) { return put(s, x, x, 1); }

V *map_del(V *m, V *k) {
  if (!m->vec.root) return m;
  int removed = 0;
  V *root = del(m->vec.root, 0, hash(k), k, &removed);
  return removed ? with_root(m, root, m->vec.n - 1) : m;
}

/* ---------- iteration ---------- */
static void walk(V *n, int d, V **out, size_t *j, int pairs) {
  HNode *hn = as_node(n);
  for (int i = 0; i < WIDTH; i++) {
    V *s = hn->k[i];
    if (!s) continue;
    if (d < LAST && s->t == T_NODE) { walk(s, d + 1, out, j, pairs); continue; }
    for (V *l = s; l; l = d == LAST && iscons(cdr(l)) ? cdr(l) : NULL) {
      V *e = d == LAST ? car(l) : l; /* a collision list, or a single entry */
      out[(*j)++] = car(e);
      if (pairs) out[(*j)++] = cdr(e);
    }
  }
}

/* Contents as a flat array: vector elements; set elements; map k0 v0 k1 v1 ...
 * A map or set builds the array on each call, which costs O(n) like any
 * traversal; count is c->vec.n. */
V **entries(V *c) {
  if (c->t == T_VEC) return c->vec.e;
  int pairs = c->t == T_MAP;
  size_t count = entry_slots(c);
  V **out = GC_MALLOC(sizeof(V *) * (count ? count : 1));
  size_t j = 0;
  if (c->vec.root) walk(c->vec.root, 0, out, &j, pairs);
  return out;
}
