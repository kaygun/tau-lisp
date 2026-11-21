/* Numbers: integers (long) and floats (double).
 * Arithmetic stays integral until a float is involved. (/ a b) is an int when
 * the division is exact, otherwise a float; quot/mod are integer division. */
#include "tau.h"

#include <limits.h>
#include <math.h>

static V *narg(V **a, const char *who) {
  V *x = arg(a, who);
  if (!isnum(x)) die("%s: expected a number, got %s", who, tname(x));
  return x;
}
static double dbl(V *x) { return x->t == T_FLT ? x->d : (double)x->i; }

enum { ADD, SUB, MUL, DIV };
static V *arith(int op, V *x, V *y) {
  if (x->t == T_INT && y->t == T_INT) {
    long p = x->i, q = y->i;
    long z;
    switch (op) {
    case ADD:
      if (__builtin_add_overflow(p, q, &z)) die("integer overflow in +");
      return num(z);
    case SUB:
      if (__builtin_sub_overflow(p, q, &z)) die("integer overflow in -");
      return num(z);
    case MUL:
      if (__builtin_mul_overflow(p, q, &z)) die("integer overflow in *");
      return num(z);
    }
    if (q == 0) die("division by zero");
    if (p == LONG_MIN && q == -1) die("integer overflow in /");
    return p % q == 0 ? num(p / q) : flt((double)p / (double)q);
  }
  double p = dbl(x), q = dbl(y);
  return flt(op == ADD ? p + q : op == SUB ? p - q : op == MUL ? p * q : p / q);
}

/* (+ ...) and (* ...) fold from the identity. (- x ...) and (/ x ...) fold
 * from their first argument; with one argument they apply it to the identity,
 * so (- x) is 0 - x and (/ x) is 1 / x. */
static V *fold(V *a, int op, const char *who) {
  V *id = num(op == ADD || op == SUB ? 0 : 1), *acc = id;
  if (op == SUB || op == DIV) {
    acc = narg(&a, who);
    if (a == NIL) return arith(op, id, acc);
  }
  while (iscons(a)) acc = arith(op, acc, narg(&a, who));
  return acc;
}
PRIM(p_add) { return fold(a, ADD, "+"); }
PRIM(p_sub) { return fold(a, SUB, "-"); }
PRIM(p_mul) { return fold(a, MUL, "*"); }
PRIM(p_div) { return fold(a, DIV, "/"); }

PRIM(p_quot) {
  long x = iarg(&a, "quot"), y = iarg(&a, "quot");
  if (!y) die("division by zero");
  if (x == LONG_MIN && y == -1) die("integer overflow in quot");
  /* pairs with mod: x = y * (quot x y) + (mod x y), with mod non-negative */
  long q = x / y;
  return num(x % y >= 0 ? q : y > 0 ? q - 1 : q + 1);
}
PRIM(p_mod) {
  V *x = narg(&a, "mod"), *y = narg(&a, "mod");
  /* the result is never negative: 0 <= (mod x y) < |y| */
  if (x->t != T_INT || y->t != T_INT) {
    double r = fmod(dbl(x), dbl(y));
    return flt(r < 0 ? r + fabs(dbl(y)) : r);
  }
  if (!y->i) die("division by zero");
  if (y->i == -1) return num(0);
  long r = x->i % y->i;
  return num(r >= 0 ? r : y->i > 0 ? r + y->i : r - y->i);
}

/* numeric comparison chains: (< 1 2 3), mixing ints and floats freely */
static int cmp(V *x, V *y) {
  if (x->t == T_INT && y->t == T_INT) return (x->i > y->i) - (x->i < y->i);
  long double p = x->t == T_INT ? (long double)x->i : (long double)x->d;
  long double q = y->t == T_INT ? (long double)y->i : (long double)y->d;
  if (isnan(p) || isnan(q)) return 2; /* unordered: every relational chain fails */
  return (p > q) - (p < q);
}
static V *chain(V *a, const char *who, int lo, int hi) { /* each cmp must be in [lo, hi] */
  V *x = narg(&a, who);
  while (iscons(a)) {
    V *y = narg(&a, who);
    int c = cmp(x, y);
    if (c < lo || c > hi) return NIL;
    x = y;
  }
  return TRUE;
}
PRIM(p_lt) { return chain(a, "<", -1, -1); }
PRIM(p_gt) { return chain(a, ">", 1, 1); }
PRIM(p_le) { return chain(a, "<=", -1, 0); }
PRIM(p_ge) { return chain(a, ">=", 0, 1); }
PRIM(p_numeq) { return chain(a, "==", 0, 0); }

/* conversions and rounding: ints pass through unchanged */
static V *to_int(V *a, double (*fn)(double), const char *who) {
  V *x = narg(&a, who);
  if (x->t == T_INT) return x;
  double d = fn(x->d);
  if (!isfinite(d) || d < (double)LONG_MIN || d >= -(double)LONG_MIN)
    die("%s: result is outside the integer range", who);
  return num((long)d);
}
PRIM(p_int) { return to_int(a, trunc, "int"); }
PRIM(p_floor) { return to_int(a, floor, "floor"); }
PRIM(p_ceil) { return to_int(a, ceil, "ceil"); }
PRIM(p_round) { return to_int(a, round, "round"); }
PRIM(p_float) { return flt(dbl(narg(&a, "float"))); }

/* float math */
#define MATH1(name, fn) PRIM(name) { return flt(fn(dbl(narg(&a, #fn)))); }
MATH1(p_sqrt, sqrt)
MATH1(p_exp, exp)
MATH1(p_log, log)
MATH1(p_sin, sin)
MATH1(p_cos, cos)
MATH1(p_tan, tan)
MATH1(p_atan, atan)
PRIM(p_pow) {
  V *x = narg(&a, "pow"), *y = narg(&a, "pow");
  if (x->t != T_INT || y->t != T_INT || y->i < 0) return flt(pow(dbl(x), dbl(y)));
  long r = 1, b = x->i; /* exact integer power */
  for (long e = y->i; e; e >>= 1) {
    if (e & 1) {
      long next;
      if (__builtin_mul_overflow(r, b, &next)) die("integer overflow in pow");
      r = next;
    }
    if (e > 1) {
      long next;
      if (__builtin_mul_overflow(b, b, &next)) die("integer overflow in pow");
      b = next;
    }
  }
  return num(r);
}

/* Modular arithmetic for the math module. Products use 128-bit
 * intermediates, so any 64-bit modulus works; results are in [0, m). */
static long modulus_arg(V **a, const char *who) {
  long m = iarg(a, who);
  if (m <= 0) die("%s: the modulus must be positive, got %ld", who, m);
  return m;
}
static long reduce(long x, long m) { long r = x % m; return r < 0 ? r + m : r; }
static long mulmod(long x, long y, long m) { return (long)((__int128)x * y % m); }
PRIM(p_mod_mul) {
  long x = iarg(&a, "%mod-mul"), y = iarg(&a, "%mod-mul"), m = modulus_arg(&a, "%mod-mul");
  return num(mulmod(reduce(x, m), reduce(y, m), m));
}
PRIM(p_mod_exp) {
  long b = iarg(&a, "%mod-exp"), e = iarg(&a, "%mod-exp"), m = modulus_arg(&a, "%mod-exp");
  if (e < 0) die("mod-exp: the exponent must be non-negative, got %ld", e);
  long r = 1 % m;
  for (b = reduce(b, m); e; e >>= 1, b = mulmod(b, b, m))
    if (e & 1) r = mulmod(r, b, m);
  return num(r);
}

void init_prim_num(void) {
  defprim("%mod-mul", p_mod_mul); defprim("%mod-exp", p_mod_exp);
  defprim("+", p_add); defprim("-", p_sub); defprim("*", p_mul); defprim("/", p_div);
  defprim("quot", p_quot); defprim("mod", p_mod);
  defprim("<", p_lt); defprim(">", p_gt); defprim("<=", p_le); defprim(">=", p_ge);
  defprim("==", p_numeq);
  defprim("float", p_float); defprim("int", p_int); defprim("floor", p_floor);
  defprim("ceil", p_ceil); defprim("round", p_round);
  defprim("sqrt", p_sqrt); defprim("exp", p_exp); defprim("log", p_log);
  defprim("sin", p_sin); defprim("cos", p_cos); defprim("tan", p_tan);
  defprim("atan", p_atan); defprim("pow", p_pow);
  intern("pi")->sym.gval = flt(M_PI);
}
