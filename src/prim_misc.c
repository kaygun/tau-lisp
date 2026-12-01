/* Equality, types, output, strings, errors (throw, %unwind-protect), apply. */
#include "tau_internal.h"

/* (= a b ...) is structural equality; use == to compare numbers by value */
PRIM(p_eq) {
  V *x = arg(&a, "=");
  while (iscons(a)) if (!equal(x, arg(&a, "="))) return NIL;
  return TRUE;
}
PRIM(p_type) { return type_kw(arg(&a, "type")); }

/* ---------- output and strings ---------- */
static V *print_line(V *values, int readable) {
  fprintf(current_out(), "%s\n", join(values, readable, " ")->str);
  return NIL;
}
PRIM(p_print) { return print_line(a, 1); }   /* strings keep their quotes */
PRIM(p_println) { return print_line(a, 0); } /* strings print raw */
PRIM(p_str) { return join(a, 0, ""); }
PRIM(p_error) { die("%s", join(a, 0, "")->str); }

/* (apply f arg ... coll) */
PRIM(p_apply) {
  V *f = arg(&a, "apply"), *h = NIL, **t = &h;
  for (; iscons(a) && iscons(cdr(a)); a = cdr(a)) t = push(t, car(a));
  *t = iscons(a) ? seq(car(a)) : NIL;
  return apply(f, h);
}

/* ---------- errors ---------- */
/* Adapt a zero-argument Tau function to the protected C callback. */
static V *call0(void *f) { return apply(f, NIL); }
/* (%unwind-protect body cleanup): call (body), then (cleanup) whether body
 * returns or raises an error; an error is raised again after cleanup.
 * with-open and with-process are built on it. (try is a special form.) */
PRIM(p_unwind_protect) {
  V *body = arg(&a, "%unwind-protect"), *cleanup = arg(&a, "%unwind-protect");
  return protect_cleanup(call0, body, call0, cleanup);
}
PRIM(p_throw) { raise_value(arg(&a, "throw")); }

/* A box is a private mutable cell, used only by memoize for its cache: the
 * box never leaves the memoized function's closure, so tau-lisp code cannot
 * observe the mutation. */
static V *box_arg(V **a, const char *who) {
  V *b = arg(a, who);
  if (!iscons(b)) die("%s: expected a box, got %s", who, tname(b));
  return b;
}
PRIM(p_box) { return cons(arg(&a, "%box"), NIL); }
PRIM(p_unbox) { return car(box_arg(&a, "%unbox")); }
PRIM(p_box_set) {
  V *b = box_arg(&a, "%box-set!");
  return car(b) = arg(&a, "%box-set!");
}

void init_prim_misc(void) {
  defprim("%box", p_box); defprim("%unbox", p_unbox); defprim("%box-set!", p_box_set);
  defprim("=", p_eq); defprim("type", p_type);
  defprim("print", p_print); defprim("println", p_println); defprim("str", p_str);
  defprim("error", p_error); defprim("throw", p_throw); defprim("apply", p_apply);
  defprim("%unwind-protect", p_unwind_protect);
}
