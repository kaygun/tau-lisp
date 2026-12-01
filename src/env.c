/* Lexical environments and structural binding patterns. */
#include "tau_internal.h"

/* ---------- environments ---------- */
struct tau_env {
  V *sym, *val;
  Env *next;
};

V *env_lookup(V *s, Env *env) {
  for (; env; env = env->next)
    if (env->sym == s) return env->val;
  if (s->sym.gval) return s->sym.gval;
  die("unbound symbol: %s", s->sym.name);
}

Env *env_bind(V *s, V *val, Env *env) {
  Env *binding = GC_MALLOC(sizeof(*binding));
  *binding = (Env){s, val, env};
  return binding;
}

Env *env_bind_argv(V *params, V *const *argv, int argc, Env *env) {
  if (!argc) return env;
  /* The published head is the allocation base. Interior links are only
   * followed during lookup and never become a closure's environment. */
  Env *bound = GC_MALLOC((size_t)argc * sizeof(*bound));
  for (int i = 0; i < argc; i++, params = cdr(params)) {
    Env *binding = &bound[argc - 1 - i];
    *binding = (Env){car(params), argv[i], env};
    env = binding;
  }
  return bound;
}

/* ---------- pattern matching ----------
 * Patterns: _  sym  literal  :keyword  'quoted  (p ... & rest)  (p . rest)
 *           [p ... & rest]  {key p ...}
 * A variable that occurs twice in one pattern must match equal values:
 * (x x) matches (1 1) but not (1 2). base is where this pattern's own
 * bindings start; bindings below it (outer scopes) may be shadowed freely. */
static int match_in(V *p, V *v, Env **env, Env *base) {
  switch (p->t) {
  case T_SYM:
    if (p == S_under) return 1;
    if (iskw(p)) return p == v;
    for (Env *e = *env; e != base; e = e->next)
      if (e->sym == p) return equal(e->val, v);
    *env = env_bind(p, v, *env);
    return 1;
  case T_CONS:
    if (car(p) == S_quote) {
      if (!iscons(cdr(p))) die("quote pattern needs a value");
      return equal(car(cdr(p)), v);
    }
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
        return match_in(p->vec.e[i + 1], vec_suffix(v, i), env, base);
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
int match_pattern(V *p, V *v, Env **env) { return match_in(p, v, env, *env); }
