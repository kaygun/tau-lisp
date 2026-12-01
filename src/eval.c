/* Evaluator.
 *
 * Scope is lexical: environments are linked bindings, and a function
 * keeps the environment it was created in. A name a function leaves free is
 * looked up in the global definition stored on the symbol.
 *
 * Every tail position loops (goto tail) instead of recursing, and (recur ...)
 * re-enters the function this eval invocation is running. */
#include "tau_internal.h"

static V *eval(V *x, Env *env);
static inline V *no_recur(V *r) { /* a value that must not be a pending recur */
  if (r->t == T_RECUR) die("recur used outside tail position");
  return r;
}
/* Evaluate x outside tail position. Inlined: a frame per nested eval is costly. */
static inline __attribute__((always_inline)) V *eval_value(V *x, Env *env) { return no_recur(eval(x, env)); }

static _Noreturn void match_fail(const char *what, V *pat, V *val) {
  die("%s %s does not match %s", what, vstr(pat), vstr(val));
}

/* a copy of vector, set or map x with f applied to every element, key and value */
static V *rebuild(V *x, V *(*f)(V *, Env *), Env *env) {
  if (x->t == T_VEC) {
    V *v = coll(T_VEC, x->vec.n);
    for (int i = 0; i < x->vec.n; i++) v->vec.e[i] = f(x->vec.e[i], env);
    return v;
  }
  V *r = coll(x->t, 0), **e = entries(x);
  for (int i = 0; i < x->vec.n; i++) {
    if (x->t == T_SET) { r = set_add(r, f(e[i], env)); continue; }
    V *k = f(e[2 * i], env); /* keys before values, left to right */
    r = map_put(r, k, f(e[2 * i + 1], env));
  }
  return r;
}

/* ---------- quasiquote ---------- */
static V *qq(V *x, Env *env);
static V *unquote(V *x, Env *env) { /* x is (unquote e) or (unquote-splicing e) */
  if (!iscons(cdr(x))) die("%s: expected 1 argument", car(x)->sym.name);
  return eval_value(car(cdr(x)), env);
}
static V *qqlist(V *x, Env *env) { /* returns a list, honoring ,@ */
  if (!iscons(x)) return qq(x, env);
  V *head = NIL, **tail = &head;
  for (; iscons(x); x = cdr(x)) {
    if (car(x) == S_unq) { /* `(a . ,b) */
      *tail = unquote(x, env);
      return head;
    }
    V *e = car(x);
    if (iscons(e) && car(e) == S_unqs)
      for (V *s = seq(unquote(e, env)); iscons(s); s = cdr(s)) tail = push(tail, car(s));
    else
      tail = push(tail, qq(e, env));
  }
  *tail = qq(x, env);
  return head;
}
static V *qq(V *x, Env *env) {
  switch (x->t) {
  case T_CONS: return qqlist(x, env);
  case T_VEC: return x->lit ? x : from_list(T_VEC, qqlist(seq(x), env));
  case T_SET: case T_MAP: return x->lit ? x : rebuild(x, qq, env);
  default: return x;
  }
}

/* ---------- helpers ---------- */
static V *evlis(V *l, Env *env) {
  V *head = NIL, **tail = &head;
  for (; iscons(l); l = cdr(l)) tail = push(tail, eval_value(car(l), env));
  return head;
}

/* the arity of a plain parameter list (distinct symbols, no & or patterns), else -1 */
static int simple_arity(V *params) {
  int n = 0;
  V *p = params;
  for (; iscons(p); p = cdr(p), n++) {
    V *s = car(p);
    if (s->t != T_SYM || s == S_under || s == S_amp || iskw(s)) return -1;
    for (V *q = params; q != p; q = cdr(q))
      if (car(q) == s) return -1;
  }
  return p == NIL ? n : -1;
}

static V *mkfn(int t, V *name, V *params, V *body, Env *env) {
  V *f = mk(t);
  f->fn.name = name;
  f->fn.params = params;
  f->fn.body = body;
  /* This self-binding is shared by every call and may be shadowed by parameters. */
  f->fn.env = t == T_FN && name != NIL ? env_bind(name, f, env) : env;
  if (t == T_FN) f->arity = simple_arity(params);
  return f;
}

static Env *let_bindings(V *bs, Env *env) {
  if (bs != NIL && !iscons(bs)) die("bindings must be a list of (pattern expr)");
  for (; iscons(bs); bs = cdr(bs)) {
    V *b = car(bs);
    if (!iscons(b) || !iscons(cdr(b))) die("binding must be (pattern expr)");
    V *val = eval_value(car(cdr(b)), env);
    if (!match_pattern(car(b), val, &env)) match_fail("let pattern", car(b), val);
  }
  return env;
}

static Env *enter_argv(V *f, V *const *argv, int argc) {
  return env_bind_argv(f->fn.params, argv, argc, f->fn.env);
}

/* Bind a function's name and parameters on top of the env it was created in. */
static Env *enter(V *f, V *args) {
  Env *env = f->fn.env;
  if (f->arity >= 0) {
    V *p = f->fn.params, *a = args;
    for (; iscons(p) && iscons(a); p = cdr(p), a = cdr(a))
      env = env_bind(car(p), car(a), env);
    if (p == NIL && a == NIL) return env;
  } else if (match_pattern(f->fn.params, args, &env)) {
    return env;
  }
  die("bad call to %s: arguments %s do not match parameters %s", name_of(f->fn.name), vstr(args),
      vstr(f->fn.params));
}

/* Evaluate argument expressions a in env and bind f's parameters; avoids
 * allocating a temporary argument list for simple functions up to 8 args. */
static Env *enter_eval(V *f, V *a, Env *env) {
  if (f->arity >= 0 && f->arity <= 8) {
    int arity = f->arity, n = 0;
    V *argv[8], *p = a;
    for (; iscons(p) && n < arity; p = cdr(p)) {
      argv[n++] = eval_value(car(p), env);
    }
    if (n == arity && p == NIL) return enter_argv(f, argv, n);
    V *args = NIL, **t = &args;
    for (int i = 0; i < n; i++) t = push(t, argv[i]);
    *t = evlis(p, env);
    return enter(f, args);
  }
  return enter(f, evlis(a, env));
}

static V *body_tail(V *body, Env *env) {
  if (!iscons(body)) return NULL;
  for (; iscons(cdr(body)); body = cdr(body)) eval_value(car(body), env);
  return car(body);
}
static V *eval_body(V *body, Env *env) {
  V *last = body_tail(body, env);
  return last ? eval(last, env) : NIL;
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
static V *hole_fn(V *f, V *a, Env *env) {
  V *params = NIL, **pt = &params, *call = cons(list2(S_quote, f), NIL), **ct = &cdr(call);
  int n = 0;
  for (; iscons(a); a = cdr(a)) {
    if (car(a) != S_under) { ct = push(ct, list2(S_quote, eval_value(car(a), env))); continue; }
    V *p = hole_param(++n);
    pt = push(pt, p);
    ct = push(ct, p);
  }
  return mkfn(T_FN, NIL, params, cons(call, NIL), NULL);
}

/* Evaluate all but the last form of body, then continue with the last one in
 * tail position. Used by every form whose body is an implicit `do`. */
#define TAIL_BODY(body)                                        \
  do {                                                         \
    x = body_tail((body), env);                                \
    if (!x) return NIL;                                        \
    goto tail;                                                 \
  } while (0)

/* ---------- try ---------- */
/* (try body... (catch pat handler...) (finally cleanup...)): the parts. */
typedef struct { V *body, *pat, *handler, *cleanup; Env *env; } Try;
static Try try_parts(V *a, Env *env) {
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
static int try_result(Try *t, Env **env, V **result) {
  if (protect(try_body, t, result)) return 1;
  if (!t->pat || !match_pattern(t->pat, errval, env)) raise_value(errval);
  return 0;
}
/* the body, and the handler if the body raises an error its pattern matches */
static V *try_guarded(void *ctx) {
  Try *t = ctx;
  V *r;
  Env *e = t->env;
  return try_result(t, &e, &r) ? r : eval_body(t->handler, e);
}
static V *try_cleanup(void *ctx) {
  Try *t = ctx;
  return no_recur(eval_body(t->cleanup, t->env));
}

static V *copy_code(V *x, Env *unused);

/* ---------- eval ---------- */
static V *eval_inner(V *x, Env *env) {
  /* The function whose body this invocation is running (in tail position):
   * (recur ...) re-enters it directly. */
  V *self = NULL;
tail:
  switch (x->t) {
  case T_SYM: return iskw(x) ? x : env_lookup(x, env);
  /* a constant literal is immutable, so it is shared */
  case T_VEC: case T_SET: case T_MAP: return x->lit ? x : rebuild(x, eval_value, env);
  case T_CONS: break;
  default: return x;
  }

  V *op = car(x), *a = cdr(x);
  switch (op->t == T_SYM ? op->sym.form : F_NONE) {
  case F_QUOTE: case F_QQ:
    if (!iscons(a) || cdr(a) != NIL) die("%s: expected 1 argument", op->sym.name);
    return op->sym.form == F_QUOTE ? car(a) : qq(car(a), env);
  case F_IF:
    if (!iscons(a) || !iscons(cdr(a))) die("if: expected condition and then-branch");
    x = eval_value(car(a), env) != NIL ? car(cdr(a)) : iscons(cdr(cdr(a))) ? car(cdr(cdr(a))) : NIL;
    goto tail;
  case F_DO: TAIL_BODY(a);
  case F_LET:
    if (!iscons(a)) die("let: expected bindings");
    env = let_bindings(car(a), env);
    TAIL_BODY(cdr(a));
  case F_LAMBDA: case F_MACRO: { /* (lambda [name] params body...) */
    V *name = NIL;
    if (iscons(a) && car(a)->t == T_SYM) {
      name = car(a);
      a = cdr(a);
    }
    if (!iscons(a)) die("%s: expected parameters", op->sym.name);
    return mkfn(op->sym.form == F_LAMBDA ? T_FN : T_MAC, name, car(a), cdr(a), env);
  }
  case F_DEF: { /* (def name expr) : top-level definition */
    if (!iscons(a) || !iscons(cdr(a))) die("def: expected name and value");
    V *t = car(a);
    if (t->t != T_SYM || iskw(t)) die("def: name must be a symbol");
    if (t->sym.form) die("def: %s is a special form and cannot be redefined", t->sym.name);
    t->sym.gval = eval_value(car(cdr(a)), env);
    return t;
  }
  case F_RECUR: {
    if (self) {
      env = enter_eval(self, a, env);
      TAIL_BODY(self->fn.body);
    }
    V *rv = mk(T_RECUR); /* handed back to apply, which re-enters the function */
    rv->c.a = evlis(a, env);
    return rv;
  }
  case F_MATCH: { /* (match e (pat [:when guard] body...) ...) */
    if (!iscons(a)) die("match: expected expression");
    V *val = eval_value(car(a), env);
    for (V *cl = cdr(a); iscons(cl); cl = cdr(cl)) {
      if (!iscons(car(cl))) die("match: clause must be (pattern body...)");
      Env *e2 = env;
      V *body = cdr(car(cl));
      if (!match_pattern(car(car(cl)), val, &e2)) continue;
      if (iscons(body) && car(body) == S_when) {
        if (!iscons(cdr(body))) die("match: :when needs a guard expression");
        if (eval_value(car(cdr(body)), e2) == NIL) continue;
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
      if (try_result(&t, &env, &r)) return no_recur(r);
      TAIL_BODY(t.handler);
    }
    return no_recur(protect_cleanup(try_guarded, &t, try_cleanup, &t));
  }
  }

  /* application */
  V *f = eval_value(op, env);
  if (f->t == T_MAC) {
    /* Expand with unevaluated args, then evaluate. The expansion replaces the
     * call in the code ("displacing" macros), so each call site expands once.
     * It is copied first: a macro may return data that the program holds, and
     * expanding the macro calls inside it must not change that data. */
    Env *menv = f->fn.env;
    if (!match_pattern(f->fn.params, a, &menv)) die("bad macro call to %s", name_of(f->fn.name));
    V *y = copy_code(no_recur(eval_body(f->fn.body, menv)), NULL);
    if (!iscons(y)) y = list2(S_do, y);
    car(x) = car(y);
    cdr(x) = cdr(y);
    goto tail;
  }
  if (has_hole(a)) return hole_fn(f, a, env);
  if (f->t == T_FN) {
    self = f;
    env = enter_eval(f, a, env);
    TAIL_BODY(f->fn.body);
  }
  return apply(f, evlis(a, env));
}

static V *eval(V *x, Env *env) {
  if (eval_depth >= TAU_MAX_EVAL_DEPTH) die("maximum recursion depth exceeded");
  eval_depth++;
  V *r = eval_inner(x, env);
  eval_depth--;
  return r;
}

/* A fresh copy of the code in form, so that evaluating it (which displaces
 * macro calls) can't change a value the program holds, such as quoted data. */
static V *copy_code(V *x, Env *unused) {
  if (!iscoll(x) || x->lit) return x;
  descend();
  V *copy = NIL, **tail = &copy;
  if (iscons(x)) {
    for (; iscons(x); x = cdr(x)) tail = push(tail, copy_code(car(x), unused));
    *tail = copy_code(x, unused);
  } else {
    copy = rebuild(x, copy_code, unused);
  }
  value_depth--;
  return copy;
}
V *eval_top(V *form) {
  V *r = eval(form, NULL);
  if (r->t == T_RECUR) die("recur used outside a function or loop");
  return r;
}
V *eval_copy(V *form) { return eval_top(copy_code(form, NULL)); }

static V *run_fn_env(V *f, Env *env) {
  V *r = eval_body(f->fn.body, env);
  while (r->t == T_RECUR) r = eval_body(f->fn.body, enter(f, r->c.a));
  return r;
}

V *apply1(V *f, V *x) {
  if (f->t == T_FN && f->arity == 1) return run_fn_env(f, enter_argv(f, &x, 1));
  return apply(f, cons(x, NIL));
}

V *apply2(V *f, V *x, V *y) {
  if (f->t == T_FN && f->arity == 2) {
    V *argv[2] = {x, y};
    return run_fn_env(f, enter_argv(f, argv, 2));
  }
  return apply(f, list2(x, y));
}

V *apply(V *f, V *args) {
  switch (f->t) {
  case T_PRIM: return f->prim.f_ctx ? f->prim.f_ctx(args, f->prim.ctx) : f->prim.f(args);
  case T_FN: return run_fn_env(f, enter(f, args));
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
