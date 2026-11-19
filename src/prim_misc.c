/* Equality, types, output, strings, errors, apply, closures. */
#include "tau.h"

/* (= a b ...) is structural equality; use == to compare numbers by value */
PRIM(p_eq) {
  V *x = arg(&a, "=");
  while (iscons(a)) if (!equal(x, arg(&a, "="))) return NIL;
  return TRUE;
}
PRIM(p_not) { return boolv(arg(&a, "not") == NIL); }
PRIM(p_atom) { return boolv(!iscons(arg(&a, "atom?"))); }
PRIM(p_type) {
  char b[64];
  snprintf(b, sizeof b, ":%s", tname(arg(&a, "type")));
  return intern(b);
}

/* ---------- output and strings ---------- */
PRIM(p_print) { puts(join(a, 1, " ")); return NIL; }   /* strings keep their quotes */
PRIM(p_println) { puts(join(a, 0, " ")); return NIL; } /* strings print raw */
PRIM(p_str) { return str(join(a, 0, "")); }
PRIM(p_error) { die("%s", join(a, 0, "")); }

/* (apply f arg ... coll) : f runs in the caller's environment */
PRIM(p_apply) {
  V *f = arg(&a, "apply"), *h = NIL, **t = &h;
  for (; iscons(a) && iscons(cdr(a)); a = cdr(a)) t = push(t, car(a));
  *t = iscons(a) ? seq(car(a)) : NIL;
  return apply(f, h, env);
}

/* ---------- closures as values ---------- */
PRIM(p_closure_extend) { /* (extend-closure C {:sym val ...}) */
  V *c = arg(&a, "extend-closure"), *m = arg(&a, "extend-closure");
  if (c->t != T_CLO || m->t != T_MAP) die("extend-closure: expected a closure and a map");
  V *r = mk(T_CLO), **e = entries(m);
  r->clo.name = c->clo.name;
  r->clo.env = c->clo.env;
  for (int i = 0; i < m->vec.n; i++) {
    V *k = e[2 * i];
    if (iskw(k)) k = intern(k->sym.name + 1);
    if (k->t != T_SYM) die("extend-closure: keys must be symbols or keywords");
    r->clo.env = bind(k, e[2 * i + 1], r->clo.env);
  }
  return r;
}
PRIM(p_closure_map) { /* (closure->map C) : innermost binding of each name */
  V *c = arg(&a, "closure->map"), *m = coll(T_MAP, 0);
  if (c->t != T_CLO) die("closure->map: not a closure");
  for (V *e = c->clo.env; e != NIL; e = cdr(e))
    if (!hm_find(m, car(car(e)))) m = map_put(m, car(car(e)), cdr(car(e)));
  return m;
}

void init_prim_misc(void) {
  defprim("=", p_eq); defprim("not", p_not); defprim("atom?", p_atom); defprim("type", p_type);
  defprim("print", p_print); defprim("println", p_println); defprim("str", p_str);
  defprim("error", p_error); defprim("apply", p_apply);
  defprim("extend-closure", p_closure_extend); defprim("closure->map", p_closure_map);
}
