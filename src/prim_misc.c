/* Equality, types, output, strings, errors (try, throw, %unwind-protect),
 * apply, closures. */
#include "tau.h"

/* (= a b ...) is structural equality; use == to compare numbers by value */
PRIM(p_eq) {
  V *x = arg(&a, "=");
  while (iscons(a)) if (!equal(x, arg(&a, "="))) return NIL;
  return TRUE;
}
PRIM(p_type) { return type_kw(arg(&a, "type")); }

/* ---------- output and strings ---------- */
PRIM(p_print) { puts(join(a, 1, " ")); return NIL; }   /* strings keep their quotes */
PRIM(p_println) { puts(join(a, 0, " ")); return NIL; } /* strings print raw */
PRIM(p_str) { return str(join(a, 0, "")); }
PRIM(p_error) { die("%s", join(a, 0, "")); }

/* (apply f arg ... coll) */
PRIM(p_apply) {
  V *f = arg(&a, "apply"), *h = NIL, **t = &h;
  for (; iscons(a) && iscons(cdr(a)); a = cdr(a)) t = push(t, car(a));
  *t = iscons(a) ? seq(car(a)) : NIL;
  return apply(f, h);
}

/* ---------- errors ---------- */
/* Call (f), catching errors: 1 with *r set if it returned, 0 if it raised one
 * (left in errval). Either way, the current closure is as it was before. */
static int protect(V *f, V **r) {
  V *clo = cur_clo;
  jmp_buf jb, *saved = errjmp;
  errjmp = &jb;
  if (setjmp(jb)) {
    errjmp = saved;
    cur_clo = clo;
    return 0;
  }
  *r = apply(f, NIL);
  errjmp = saved;
  return 1;
}
/* (%try body handler): call (body); if it raises an error, call (handler err)
 * instead. The core library's try macro is built on this and %unwind-protect. */
PRIM(p_try) {
  V *body = arg(&a, "%try"), *handler = arg(&a, "%try"), *r;
  return protect(body, &r) ? r : apply(handler, cons(errval, NIL));
}
/* (%unwind-protect body cleanup): call (body), then (cleanup) whether body
 * returns or raises an error; an error is raised again after cleanup. The
 * finally clause of try, and with-open and with-process, are built on it. */
PRIM(p_unwind_protect) {
  V *body = arg(&a, "%unwind-protect"), *cleanup = arg(&a, "%unwind-protect"), *r;
  int ok = protect(body, &r);
  V *err = errval;
  apply(cleanup, NIL);
  if (!ok) raise_value(err);
  return r;
}
PRIM(p_throw) { raise_value(arg(&a, "throw")); }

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
  V *c = arg(&a, "closure->map");
  if (c->t != T_CLO) die("closure->map: not a closure");
  return closure_map(c);
}

void init_prim_misc(void) {
  defprim("=", p_eq); defprim("type", p_type);
  defprim("print", p_print); defprim("println", p_println); defprim("str", p_str);
  defprim("error", p_error); defprim("throw", p_throw); defprim("apply", p_apply);
  defprim("%try", p_try); defprim("%unwind-protect", p_unwind_protect);
  defprim("extend-closure", p_closure_extend); defprim("closure->map", p_closure_map);
}
