/* Evaluator.
 *
 * Environments are alists ((sym . val) ...); lookup falls back to the global
 * definition stored on the symbol. Functions capture nothing: a call runs in
 * the caller's environment, and (with-closure C body...) runs body in C.
 *
 * Every tail position loops (goto tail) instead of recursing, and (recur ...)
 * re-enters the function this eval invocation is running, or hands its values
 * back to the nearest enclosing loop. */
#include "tau.h"

#include <string.h>

/* ---------- environments ---------- */
static V *lookup(V *s, V *env) {
  for (; env != NIL; env = cdr(env))
    if (car(car(env)) == s) return cdr(car(env));
  if (s->sym.gval) return s->sym.gval;
  die("unbound symbol: %s", s->sym.name);
}

V *bind(V *s, V *val, V *env) { return cons(cons(s, val), env); }

/* Calls run in the caller's environment, so loops would stack up shadowed
 * bindings. prune() drops, from the old part of an env, the nearest older
 * binding of each newly bound symbol (bounded scan; correctness never
 * depends on it because shadowed bindings are invisible anyway). */
static V *prune(V *top, V *base) {
  V *syms[32], *e;
  int n = 0;
  for (e = top; e != base && n < 32; e = cdr(e)) syms[n++] = car(car(e));
  if (e != base || n == 0) return top;
  /* pass 1: find the shadowed cells within the scan budget, without allocating */
  V *hits[32], *last = NULL;
  int nh = 0, budget = 64;
  for (e = base; e != NIL && nh < n && budget-- > 0; e = cdr(e))
    for (int i = 0; i < n; i++)
      if (syms[i] == car(car(e))) { syms[i] = NULL; hits[nh++] = e; last = e; break; }
  if (!nh) return top;
  /* pass 2: copy the new bindings and the old prefix through the last hit, minus the hits */
  V *head = NIL, **t = &head;
  for (e = top; e != base; e = cdr(e)) t = push(t, car(e));
  for (e = base;; e = cdr(e)) {
    int hit = 0;
    for (int i = 0; i < nh; i++) if (hits[i] == e) { hit = 1; break; }
    if (!hit) t = push(t, car(e));
    if (e == last) break;
  }
  *t = cdr(last);
  return head;
}

/* ---------- pattern matching ----------
 * Patterns: _  sym  literal  :keyword  'quoted  (p ... & rest)  (p . rest)
 *           [p ... & rest]  {key p ...}  */
static int match(V *p, V *v, V **env) {
  switch (p->t) {
  case T_SYM:
    if (p == S_under) return 1;
    if (iskw(p)) return p == v;
    *env = bind(p, v, *env);
    return 1;
  case T_CONS:
    if (car(p) == S_quote) return equal(car(cdr(p)), v);
    for (; iscons(p); p = cdr(p)) {
      if (car(p) == S_amp) return match(car(cdr(p)), v, env);
      if (!iscons(v) || !match(car(p), car(v), env)) return 0;
      v = cdr(v);
    }
    return p == NIL ? v == NIL : match(p, v, env);
  case T_VEC: {
    if (v->t != T_VEC) return 0;
    int i;
    for (i = 0; i < p->vec.n; i++) {
      if (p->vec.e[i] == S_amp) {
        if (i + 1 >= p->vec.n) die("& must be followed by a pattern");
        int n = v->vec.n > i ? v->vec.n - i : 0;
        V *rest = coll(T_VEC, n);
        memcpy(rest->vec.e, v->vec.e + i, sizeof(V *) * (size_t)n);
        return match(p->vec.e[i + 1], rest, env);
      }
      if (i >= v->vec.n || !match(p->vec.e[i], v->vec.e[i], env)) return 0;
    }
    return i == v->vec.n;
  }
  case T_MAP: {
    if (v->t != T_MAP) return 0;
    V **e = entries(p);
    for (int i = 0; i < p->vec.n; i++) {
      V *k = e[2 * i];
      if (iscons(k) && car(k) == S_quote) k = car(cdr(k));
      V *f = hm_find(v, k);
      if (!f || !match(e[2 * i + 1], cdr(f), env)) return 0;
    }
    return 1;
  }
  case T_SET: die("set patterns are not supported");
  default: return equal(p, v);
  }
}

static _Noreturn void match_fail(const char *what, V *pat, V *val) {
  die("%s %s does not match %s", what, vstr(pat), vstr(val));
}

/* a copy of set or map x with f applied to every element, key and value */
static V *rebuild(V *x, V *(*f)(V *, V *), V *env) {
  V *r = coll(x->t, 0), **e = entries(x);
  for (int i = 0; i < x->vec.n; i++) {
    if (x->t == T_SET) { r = set_add(r, f(e[i], env)); continue; }
    V *k = f(e[2 * i], env); /* keys before values, left to right */
    r = map_put(r, k, f(e[2 * i + 1], env));
  }
  return r;
}

/* ---------- quasiquote ---------- */
static V *qq(V *x, V *env);
static V *qqlist(V *x, V *env) { /* returns a list, honoring ,@ */
  if (!iscons(x)) return qq(x, env);
  if (car(x) == S_unq) return eval(car(cdr(x)), env);
  V *head = NIL, **tail = &head;
  for (; iscons(x); x = cdr(x)) {
    if (car(x) == S_unq) { *tail = eval(car(cdr(x)), env); return head; } /* `(a . ,b) */
    V *e = car(x);
    if (iscons(e) && car(e) == S_unqs)
      for (V *s = seq(eval(car(cdr(e)), env)); iscons(s); s = cdr(s)) tail = push(tail, car(s));
    else
      tail = push(tail, qq(e, env));
  }
  *tail = qq(x, env);
  return head;
}
static V *qq(V *x, V *env) {
  switch (x->t) {
  case T_CONS: return qqlist(x, env);
  case T_VEC: return x->lit ? x : from_list(T_VEC, qqlist(seq(x), env));
  case T_SET: case T_MAP: return x->lit ? x : rebuild(x, qq, env);
  default: return x;
  }
}

/* ---------- helpers ---------- */
static V *evlis(V *l, V *env) {
  V *head = NIL, **tail = &head;
  for (; iscons(l); l = cdr(l)) {
    V *v = eval(car(l), env);
    if (v->t == T_RECUR) die("recur used outside tail position");
    tail = push(tail, v);
  }
  return head;
}

static V *mkfn(int t, V *name, V *params, V *body) {
  V *f = mk(t);
  f->fn.name = name;
  f->fn.params = params;
  f->fn.body = body;
  return f;
}

static V *let_bindings(V *bs, V *env) {
  V *base = env;
  if (bs != NIL && !iscons(bs)) die("bindings must be a list of (pattern expr)");
  for (; iscons(bs); bs = cdr(bs)) {
    V *b = car(bs);
    if (!iscons(b) || !iscons(cdr(b))) die("binding must be (pattern expr)");
    V *val = eval(car(cdr(b)), env);
    if (!match(car(b), val, &env)) match_fail("let pattern", car(b), val);
  }
  return prune(env, base);
}


/* Bind a function's name and parameters on top of the caller's env. */
static V *enter(V *f, V *args, V *base) {
  V *env = base;
  if (f->fn.name != NIL) env = bind(f->fn.name, f, env);
  if (!match(f->fn.params, args, &env))
    die("bad call to %s: arguments %s do not match parameters %s", name_of(f->fn.name), vstr(args),
        vstr(f->fn.params));
  return prune(env, base);
}

static V *eval_body(V *body, V *env) {
  if (!iscons(body)) return NIL;
  for (; iscons(cdr(body)); body = cdr(body)) eval(car(body), env);
  return eval(car(body), env);
}

/* (loop ((pat init) ...) body...) ; (recur new ...) rebinds and repeats */
static V *eval_loop(V *a, V *env) {
  V *base = env, *pats = NIL, **pt = &pats;
  for (V *b = car(a); iscons(b); b = cdr(b)) pt = push(pt, car(car(b)));
  V *e = let_bindings(car(a), env);
  for (;;) {
    V *r = eval_body(cdr(a), e);
    if (r->t != T_RECUR) return r;
    e = base;
    V *vals = r->c.a, *ps = pats;
    for (; iscons(ps) && iscons(vals); ps = cdr(ps), vals = cdr(vals))
      if (!match(car(ps), car(vals), &e)) match_fail("recur value for", car(ps), car(vals));
    if (ps != NIL || vals != NIL) die("recur: wrong number of values for loop");
    e = prune(e, base);
  }
}

/* A call with holes, (f a _ b _), evaluates f and the other arguments now and
 * returns (lambda (%1 %2) ('f 'a %1 'b %2)): partial application that
 * captures values, since functions do not capture variables. */
static int has_hole(V *a) {
  for (; iscons(a); a = cdr(a)) if (car(a) == S_under) return 1;
  return 0;
}
static V *hole_param(int n) { /* the symbol %n, cached */
  static V *cache[32];
  if (n < 32 && cache[n]) return cache[n];
  char name[16];
  snprintf(name, sizeof name, "%%%d", n);
  V *p = intern(name);
  if (n < 32) cache[n] = p;
  return p;
}
static V *hole_fn(V *f, V *a, V *env) {
  V *params = NIL, **pt = &params, *call = cons(list2(S_quote, f), NIL), **ct = &cdr(call);
  int n = 0;
  for (; iscons(a); a = cdr(a)) {
    if (car(a) != S_under) { ct = push(ct, list2(S_quote, eval(car(a), env))); continue; }
    V *p = hole_param(++n);
    pt = push(pt, p);
    ct = push(ct, p);
  }
  return mkfn(T_FN, NIL, params, cons(call, NIL));
}

/* Evaluate all but the last form of body, then continue with the last one in
 * tail position. Used by every form whose body is an implicit `do`. */
#define TAIL_BODY(body)                                        \
  do {                                                         \
    V *b_ = (body);                                            \
    if (!iscons(b_)) return NIL;                               \
    for (; iscons(cdr(b_)); b_ = cdr(b_)) eval(car(b_), env);  \
    x = car(b_);                                               \
    goto tail;                                                 \
  } while (0)

/* ---------- eval ---------- */
V *eval(V *x, V *env) {
  /* The function whose body this invocation is running (in tail position),
   * and the env it was called from: (recur ...) re-enters it directly. */
  V *self = NULL, *selfbase = NIL;
tail:
  switch (x->t) {
  case T_SYM: return iskw(x) ? x : lookup(x, env);
  case T_VEC: {
    if (x->lit) return x; /* constant literal: immutable, so share it */
    V *v = coll(T_VEC, x->vec.n);
    for (int i = 0; i < x->vec.n; i++) v->vec.e[i] = eval(x->vec.e[i], env);
    return v;
  }
  case T_SET: case T_MAP: return x->lit ? x : rebuild(x, eval, env);
  case T_CONS: break;
  default: return x;
  }

  V *op = car(x), *a = cdr(x);
  switch (op->t == T_SYM ? op->sym.form : F_NONE) {
  case F_QUOTE: return car(a);
  case F_QQ: return qq(car(a), env);
  case F_IF:
    x = eval(car(a), env) != NIL ? car(cdr(a)) : iscons(cdr(cdr(a))) ? car(cdr(cdr(a))) : NIL;
    goto tail;
  case F_COND:
    for (; iscons(a); a = cdr(a))
      if (car(car(a)) == S_else || eval(car(car(a)), env) != NIL) TAIL_BODY(cdr(car(a)));
    return NIL;
  case F_AND: case F_OR: {
    int is_and = op->sym.form == F_AND;
    V *r = is_and ? TRUE : NIL;
    for (; iscons(a); a = cdr(a)) {
      if (cdr(a) == NIL) { x = car(a); goto tail; }
      r = eval(car(a), env);
      if ((r == NIL) == is_and) return r;
    }
    return r;
  }
  case F_DO: TAIL_BODY(a);
  case F_LET:
    env = let_bindings(car(a), env);
    TAIL_BODY(cdr(a));
  case F_LAMBDA: case F_MACRO: { /* (lambda [name] params body...) */
    V *name = NIL;
    if (car(a)->t == T_SYM) { name = car(a); a = cdr(a); }
    return mkfn(op->sym.form == F_LAMBDA ? T_FN : T_MAC, name, car(a), cdr(a));
  }
  case F_DEF: { /* (def name expr) : top-level definition */
    V *t = car(a);
    if (t->t != T_SYM || iskw(t)) die("def: name must be a symbol");
    if (t->sym.form) die("def: %s is a special form and cannot be redefined", t->sym.name);
    t->sym.gval = eval(car(cdr(a)), env);
    return t;
  }
  case F_CLOSURE: { /* (closure [name] ((pat expr) ...)) */
    V *name = NIL;
    if (car(a)->t == T_SYM) { name = car(a); a = cdr(a); }
    V *c = mk(T_CLO);
    c->clo.name = name;
    c->clo.env = let_bindings(car(a), NIL);
    if (name != NIL) name->sym.gval = c;
    return c;
  }
  case F_WITH: { /* (with-closure C body...) : body runs in C only */
    V *c = eval(car(a), env);
    if (c->t != T_CLO) die("with-closure: %s is not a closure", tname(c));
    env = c->clo.env;
    TAIL_BODY(cdr(a));
  }
  case F_RECUR: {
    V *vals = evlis(a, env);
    if (self) {
      env = enter(self, vals, selfbase);
      TAIL_BODY(self->fn.body);
    }
    V *rv = mk(T_RECUR); /* handed back to the enclosing loop or apply */
    rv->c.a = vals;
    return rv;
  }
  case F_LOOP: return eval_loop(a, env);
  case F_MATCH: { /* (match e (pat [:when guard] body...) ...) */
    V *val = eval(car(a), env);
    for (V *cl = cdr(a); iscons(cl); cl = cdr(cl)) {
      V *e2 = env, *body = cdr(car(cl));
      if (!match(car(car(cl)), val, &e2)) continue;
      if (iscons(body) && car(body) == S_when) {
        if (eval(car(cdr(body)), e2) == NIL) continue;
        body = cdr(cdr(body));
      }
      env = e2;
      TAIL_BODY(body);
    }
    die("no match clause for %s", vstr(val));
  }
  }

  /* application: the callee runs in the caller's environment */
  V *f = eval(op, env);
  if (f->t == T_MAC) { /* expand with unevaluated args, then evaluate */
    V *menv = NIL;
    if (!match(f->fn.params, a, &menv)) die("bad macro call to %s", name_of(f->fn.name));
    x = eval_body(f->fn.body, menv);
    goto tail;
  }
  if (has_hole(a)) return hole_fn(f, a, env);
  V *args = evlis(a, env);
  if (f->t == T_FN) {
    self = f;
    selfbase = env;
    env = enter(f, args, env);
    TAIL_BODY(f->fn.body);
  }
  return apply(f, args, env);
}

V *apply(V *f, V *args, V *env) {
  switch (f->t) {
  case T_PRIM: return f->prim.f(args, env);
  case T_FN: {
    V *r = eval_body(f->fn.body, enter(f, args, env));
    while (r->t == T_RECUR) r = eval_body(f->fn.body, enter(f, r->c.a, env));
    return r;
  }
  /* collections are callable: ([1 2 3] 0), ({:a 1} :a), (#{1} 1) */
  case T_VEC: case T_MAP: case T_SET:
    if (!iscons(args)) die("calling a collection needs a key");
    return coll_get(f, car(args), iscons(cdr(args)) ? car(cdr(args)) : NIL);
  }
  die("not a function: %s", vstr(f));
}
