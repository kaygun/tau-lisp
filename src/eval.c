/* Evaluator.
 *
 * Scope is lexical: environments are alists ((sym . val) ...), and a function
 * keeps the environment it was created in. A name a function leaves free is
 * looked up in the global definition stored on the symbol.
 *
 * Every tail position loops (goto tail) instead of recursing, and (recur ...)
 * re-enters the function this eval invocation is running. */
#include "tau.h"

#include <string.h>

/* ---------- environments ---------- */
static V *lookup(V *s, V *env) {
  for (; env != NIL; env = cdr(env))
    if (car(car(env)) == s) return cdr(car(env));
  if (s->sym.gval) return s->sym.gval;
  die("unbound symbol: %s", s->sym.name);
}

static V *bind(V *s, V *val, V *env) { return cons(cons(s, val), env); }

/* ---------- pattern matching ----------
 * Patterns: _  sym  literal  :keyword  'quoted  (p ... & rest)  (p . rest)
 *           [p ... & rest]  {key p ...}
 * A variable that occurs twice in one pattern must match equal values:
 * (x x) matches (1 1) but not (1 2). base is where this pattern's own
 * bindings start; bindings below it (outer scopes) may be shadowed freely. */
static int match_in(V *p, V *v, V **env, V *base) {
  switch (p->t) {
  case T_SYM:
    if (p == S_under) return 1;
    if (iskw(p)) return p == v;
    for (V *e = *env; e != base; e = cdr(e))
      if (car(car(e)) == p) return equal(cdr(car(e)), v);
    *env = bind(p, v, *env);
    return 1;
  case T_CONS:
    if (car(p) == S_quote) return equal(car(cdr(p)), v);
    for (; iscons(p); p = cdr(p)) {
      if (car(p) == S_amp) {
        if (!iscons(cdr(p)) || cdr(cdr(p)) != NIL) die("& must be followed by exactly one pattern");
        return match_in(car(cdr(p)), v, env, base);
      }
      if (!iscons(v) || !match_in(car(p), car(v), env, base)) return 0;
      v = cdr(v);
    }
    return p == NIL ? v == NIL : match_in(p, v, env, base);
  case T_VEC: {
    if (v->t != T_VEC) return 0;
    int i;
    for (i = 0; i < p->vec.n; i++) {
      if (p->vec.e[i] == S_amp) {
        if (i + 2 != p->vec.n) die("& must be followed by exactly one pattern");
        int n = v->vec.n > i ? v->vec.n - i : 0;
        V *rest = coll(T_VEC, n);
        memcpy(rest->vec.e, v->vec.e + i, sizeof(V *) * (size_t)n);
        return match_in(p->vec.e[i + 1], rest, env, base);
      }
      if (i >= v->vec.n || !match_in(p->vec.e[i], v->vec.e[i], env, base)) return 0;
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
      if (!f || !match_in(e[2 * i + 1], cdr(f), env, base)) return 0;
    }
    return 1;
  }
  case T_SET: die("set patterns are not supported");
  default: return equal(p, v);
  }
}
static int match(V *p, V *v, V **env) { return match_in(p, v, env, *env); }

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

static V *mkfn(int t, V *name, V *params, V *body, V *env) {
  V *f = mk(t);
  f->fn.name = name;
  f->fn.params = params;
  f->fn.body = body;
  f->fn.env = env;
  return f;
}

static V *let_bindings(V *bs, V *env) {
  if (bs != NIL && !iscons(bs)) die("bindings must be a list of (pattern expr)");
  for (; iscons(bs); bs = cdr(bs)) {
    V *b = car(bs);
    if (!iscons(b) || !iscons(cdr(b))) die("binding must be (pattern expr)");
    V *val = eval(car(cdr(b)), env);
    if (!match(car(b), val, &env)) match_fail("let pattern", car(b), val);
  }
  return env;
}

/* Bind a function's name and parameters on top of the env it was created in. */
static V *enter(V *f, V *args) {
  V *env = f->fn.env;
  if (f->fn.name != NIL) env = bind(f->fn.name, f, env);
  if (!match(f->fn.params, args, &env))
    die("bad call to %s: arguments %s do not match parameters %s", name_of(f->fn.name), vstr(args),
        vstr(f->fn.params));
  return env;
}

static V *eval_body(V *body, V *env) {
  if (!iscons(body)) return NIL;
  for (; iscons(cdr(body)); body = cdr(body)) eval(car(body), env);
  return eval(car(body), env);
}

/* A call with holes, (f a _ b _), evaluates f and the other arguments now and
 * returns (lambda (%1 %2) ('f 'a %1 'b %2)): partial application that
 * captures their values at that moment. */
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
  return mkfn(T_FN, NIL, params, cons(call, NIL), NIL);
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

/* ---------- try ---------- */
int protect(V *(*fn)(void *), void *ctx, V **r) {
  jmp_buf jb, *saved = errjmp;
  errjmp = &jb;
  if (setjmp(jb)) {
    errjmp = saved;
    return 0;
  }
  *r = fn(ctx);
  errjmp = saved;
  return 1;
}

/* (try body... (catch pat handler...) (finally cleanup...)): the parts. */
typedef struct { V *body, *pat, *handler, *cleanup, *env; } Try;
static Try try_parts(V *a, V *env) {
  static V *S_catch, *S_finally;
  if (!S_catch) { S_catch = intern("catch"); S_finally = intern("finally"); }
  Try t = {NIL, NULL, NIL, NULL, env};
  V **bt = &t.body;
  for (; iscons(a); a = cdr(a)) {
    V *f = car(a);
    if (iscons(f) && car(f) == S_catch) {
      if (!iscons(cdr(f))) die("try: catch needs a pattern for the error");
      t.pat = car(cdr(f));
      t.handler = cdr(cdr(f));
    } else if (iscons(f) && car(f) == S_finally) {
      t.cleanup = cdr(f);
    } else {
      bt = push(bt, f);
    }
  }
  return t;
}
static V *try_body(void *t) { return eval_body(((Try *)t)->body, ((Try *)t)->env); }
/* the body, and the handler if the body raises an error its pattern matches */
static V *try_guarded(void *ctx) {
  Try *t = ctx;
  V *r, *e = t->env;
  if (protect(try_body, t, &r)) return r;
  if (t->pat && match(t->pat, errval, &e)) return eval_body(t->handler, e);
  raise_value(errval);
}
static V *no_recur(V *r) { /* the body is never in tail position */
  if (r->t == T_RECUR) die("recur used outside tail position");
  return r;
}

/* ---------- eval ---------- */
V *eval(V *x, V *env) {
  /* The function whose body this invocation is running (in tail position):
   * (recur ...) re-enters it directly. */
  V *self = NULL;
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
  case F_DO: TAIL_BODY(a);
  case F_LET:
    env = let_bindings(car(a), env);
    TAIL_BODY(cdr(a));
  case F_LAMBDA: case F_MACRO: { /* (lambda [name] params body...) */
    V *name = NIL;
    if (car(a)->t == T_SYM) { name = car(a); a = cdr(a); }
    return mkfn(op->sym.form == F_LAMBDA ? T_FN : T_MAC, name, car(a), cdr(a), env);
  }
  case F_DEF: { /* (def name expr) : top-level definition */
    V *t = car(a);
    if (t->t != T_SYM || iskw(t)) die("def: name must be a symbol");
    if (t->sym.form) die("def: %s is a special form and cannot be redefined", t->sym.name);
    t->sym.gval = eval(car(cdr(a)), env);
    return t;
  }
  case F_RECUR: {
    V *vals = evlis(a, env);
    if (self) {
      env = enter(self, vals);
      TAIL_BODY(self->fn.body);
    }
    V *rv = mk(T_RECUR); /* handed back to apply, which re-enters the function */
    rv->c.a = vals;
    return rv;
  }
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
  case F_TRY: {
    /* The body runs with the handler active, so it is not in tail position.
     * Without finally, the handler is: it runs after the error is caught. An
     * error the catch pattern does not match passes through. */
    Try t = try_parts(a, env);
    V *r;
    if (!t.cleanup) {
      if (protect(try_body, &t, &r)) return no_recur(r);
      V *e2 = env;
      if (!t.pat || !match(t.pat, errval, &e2)) raise_value(errval);
      env = e2;
      TAIL_BODY(t.handler);
    }
    int ok = protect(try_guarded, &t, &r);
    V *err = errval;
    eval_body(t.cleanup, env);
    if (!ok) raise_value(err);
    return no_recur(r);
  }
  }

  /* application */
  V *f = eval(op, env);
  if (f->t == T_MAC) {
    /* Expand with unevaluated args, then evaluate. The expansion replaces the
     * call in the code ("displacing" macros), so each call site expands once. */
    V *menv = f->fn.env;
    if (!match(f->fn.params, a, &menv)) die("bad macro call to %s", name_of(f->fn.name));
    V *y = eval_body(f->fn.body, menv);
    if (!iscons(y)) y = list2(S_do, y);
    car(x) = car(y);
    cdr(x) = cdr(y);
    goto tail;
  }
  if (has_hole(a)) return hole_fn(f, a, env);
  V *args = evlis(a, env);
  if (f->t == T_FN) {
    self = f;
    env = enter(f, args);
    TAIL_BODY(f->fn.body);
  }
  return apply(f, args);
}

/* A fresh copy of the code in form, so that evaluating it (which displaces
 * macro calls) can't change a value the program holds, such as quoted data. */
static V *copy_code(V *x, V *unused) {
  if (iscons(x)) return cons(copy_code(car(x), unused), copy_code(cdr(x), unused));
  if (x->lit) return x;
  if (x->t == T_VEC) return from_list(T_VEC, copy_code(seq(x), unused));
  if (x->t == T_SET || x->t == T_MAP) return rebuild(x, copy_code, unused);
  return x;
}
V *eval_copy(V *form) { return eval(copy_code(form, NIL), NIL); }

V *apply(V *f, V *args) {
  switch (f->t) {
  case T_PRIM: return f->prim.f(args);
  case T_FN: {
    V *r = eval_body(f->fn.body, enter(f, args));
    while (r->t == T_RECUR) r = eval_body(f->fn.body, enter(f, r->c.a));
    return r;
  }
  /* collections are callable: ([1 2 3] 0), ({:a 1} :a), (#{1} 1) */
  case T_VEC: case T_MAP: case T_SET:
    if (!iscons(args)) die("calling a collection needs a key");
    if (iscons(cdr(args))) return coll_get(f, car(args), car(cdr(args)));
    /* without a default, an index outside a vector is an error, not nil */
    if (f->t == T_VEC && isint(car(args)) &&
        (car(args)->t == T_BIG || car(args)->i < 0 || car(args)->i >= f->vec.n))
      die("vector index %s out of range for a vector of length %d", vstr(car(args)), f->vec.n);
    return coll_get(f, car(args), NIL);
  }
  die("not a function: %s", vstr(f));
}
