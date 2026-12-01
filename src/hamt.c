/* Structural equality and hashing, and persistent hash tries for maps and sets.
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

/* ---------- equality (structural; 1 and 1.0 are different values) ---------- */
static int equal_items(V *a, V *b) { /* two collections of the same type */
  switch (a->t) {
  case T_CONS: /* loop on the tail */
    for (; a != b && iscons(a) && iscons(b); a = cdr(a), b = cdr(b))
      if (!equal(car(a), car(b))) return 0;
    return equal(a, b); /* nil, dotted tails, or a shared tail */
  case T_VEC:
    if (a->vec.n != b->vec.n) return 0;
    for (int i = 0; i < a->vec.n; i++)
      if (!equal(a->vec.e[i], b->vec.e[i])) return 0;
    return 1;
  default: { /* sets and maps: same size, and every entry of a found in b */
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
}
int equal(V *a, V *b) {
  if (a == b) return 1;
  if (a->t != b->t) return 0;
  switch (a->t) {
  case T_INT: return a->i == b->i;
  case T_BIG: return mpz_cmp(a->z, b->z) == 0;
  case T_FLT: return a->d == b->d;
  case T_STR: return !strcmp(a->str, b->str);
  case T_CONS: case T_VEC: case T_SET: case T_MAP: {
    descend();
    int r = equal_items(a, b);
    value_depth--;
    return r;
  }
  default: return 0; /* compared by identity */
  }
}

/* ---------- hashing, consistent with equal() ---------- */
static uint64_t mix(uint64_t x) { /* splitmix64 finalizer */
  x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ULL;
  x ^= x >> 27; x *= 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

static uint64_t hash(V *x);
static uint64_t hash_in(V *x) {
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

static uint64_t hash(V *x) {
  if (!iscoll(x)) return hash_in(x);
  descend();
  uint64_t r = hash_in(x);
  value_depth--;
  return r;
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
  for (int d = 0;; d++) {
    V *s = as_node(n)->k[slot(h, d)];
    if (!s) return NULL;
    if (d == LAST) {
      for (; iscons(s); s = cdr(s)) if (equal(car(car(s)), k)) return car(s);
      return NULL;
    }
    if (s->t != T_NODE) return equal(car(s), k) ? s : NULL;
    n = s;
  }
}

/* A null entry deletes the key. The change reports the size delta, or
 * UNCHANGED when the key was absent on deletion or present in a set. */
enum { UNCHANGED = 2 };

static V *edit_bucket(V *bucket, V *key, V *entry, int keep, int *change) {
  V *out = NIL;
  *change = entry ? 1 : UNCHANGED;
  for (V *xs = bucket; xs && iscons(xs); xs = cdr(xs)) {
    V *item = car(xs);
    if (equal(car(item), key)) {
      if (keep) { *change = UNCHANGED; return bucket; }
      *change = entry ? 0 : -1;
      item = entry;
    }
    if (item) out = cons(item, out);
  }
  if (*change == 1) out = cons(entry, out);
  return out == NIL ? NULL : out;
}

static V *edit(V *n, int d, uint64_t h, V *key, V *entry, int keep, int *change) {
  int i = slot(h, d);
  V *s = n ? as_node(n)->k[i] : NULL, *next = entry;
  if (d == LAST) {
    next = edit_bucket(s, key, entry, keep, change);
  } else if (!s) {
    *change = entry ? 1 : UNCHANGED;
  } else if (s->t == T_NODE) {
    next = edit(s, d + 1, h, key, entry, keep, change);
  } else if (equal(car(s), key)) {
    *change = keep ? UNCHANGED : entry ? 0 : -1;
  } else if (entry) {
    int ignored;
    V *child = edit(NULL, d + 1, hash(car(s)), car(s), s, 0, &ignored);
    next = edit(child, d + 1, h, key, entry, keep, change);
  } else {
    *change = UNCHANGED;
  }
  if (*change == UNCHANGED) return n;
  V *r = node(n);
  as_node(r)->k[i] = next;
  if (next) return r;
  for (int j = 0; j < WIDTH; j++) if (as_node(r)->k[j]) return r;
  return NULL;
}

static V *update(V *c, V *key, V *entry, int keep) {
  int change;
  V *root = edit(c->vec.root, 0, hash(key), key, entry, keep, &change);
  if (change == UNCHANGED) return c;
  V *r = mk(c->t);
  r->vec.root = root;
  r->vec.n = c->vec.n + change;
  return r;
}
V *map_put(V *m, V *k, V *v) { return update(m, k, cons(k, v), 0); }
V *set_add(V *s, V *x) { return update(s, x, cons(x, x), 1); }
V *map_del(V *m, V *k) { return m->vec.root ? update(m, k, NULL, 0) : m; }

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
