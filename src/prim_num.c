/* Numbers: integers of any size and floats (double).
 * Arithmetic stays integral until a float is involved. (/ a b) is an int when
 * the division is exact, otherwise a float; quot/mod are integer division.
 * Integers are longs (T_INT) while they fit; every operation has a fast path
 * for those and moves to GMP (T_BIG) when a result overflows or an argument
 * is already big. take_big() turns a result that fits back into a T_INT. */
#include "tau_internal.h"

#include <limits.h>
#include <math.h>

static V *narg(V **a, const char *who) {
  V *x = arg(a, who);
  if (!isnum(x)) die("%s: expected a number, got %s", who, tname(x));
  return x;
}
static int mpz_sgn_v(V *x) { return x->t == T_BIG ? mpz_sgn(x->z) : (x->i > 0) - (x->i < 0); }

/* p / q as a double, for integers too large for a double each */
static double ratio(mpz_srcptr p, mpz_srcptr q) {
  long ep, eq;
  double dp = mpz_get_d_2exp(&ep, p), dq = mpz_get_d_2exp(&eq, q);
  return ldexp(dp / dq, (int)(ep - eq));
}

/* Borrow a big operand's limbs. Small operands use a temporary GMP integer. */
static mpz_srcptr integer_operand(V *v, mpz_ptr tmp) {
  if (v->t == T_BIG) return v->z;
  mpz_init_set_si(tmp, v->i);
  return tmp;
}

enum { ADD, SUB, MUL, DIV };
static V *big_arith(int op, V *x, V *y) {
  mpz_t px, qy, r;
  mpz_srcptr p = integer_operand(x, px), q = integer_operand(y, qy);
  mpz_init(r);
  switch (op) {
  case ADD: mpz_add(r, p, q); break;
  case SUB: mpz_sub(r, p, q); break;
  case MUL: mpz_mul(r, p, q); break;
  default:
    if (!mpz_sgn(q)) die("division by zero");
    if (!mpz_divisible_p(p, q)) return flt(ratio(p, q));
    mpz_divexact(r, p, q);
  }
  return take_big(r);
}
static V *arith(int op, V *x, V *y) {
  if (x->t == T_INT && y->t == T_INT) {
    long p = x->i, q = y->i, z;
    switch (op) {
    case ADD: if (!__builtin_add_overflow(p, q, &z)) return num(z); break;
    case SUB: if (!__builtin_sub_overflow(p, q, &z)) return num(z); break;
    case MUL: if (!__builtin_mul_overflow(p, q, &z)) return num(z); break;
    default:
      if (q == 0) die("division by zero");
      if (p == LONG_MIN && q == -1) break;
      return p % q == 0 ? num(p / q) : flt((double)p / (double)q);
    }
    return big_arith(op, x, y);
  }
  if (isint(x) && isint(y)) return big_arith(op, x, y);
  double p = num_dbl(x), q = num_dbl(y);
  return flt(op == ADD ? p + q : op == SUB ? p - q : op == MUL ? p * q : p / q);
}

/* (+ ...) and (* ...) fold from the identity. (- x ...) and (/ x ...) fold
 * from their first argument; with one argument they apply it to the identity,
 * so (- x) is 0 - x and (/ x) is 1 / x. */
static V *fold(V *a, int op, const char *who) {
  if (!iscons(a)) {
    if (op == ADD || op == MUL) return num(op == ADD ? 0 : 1);
    die("%s: too few arguments", who);
  }
  V *acc = narg(&a, who);
  if (!iscons(a) && (op == SUB || op == DIV))
    return arith(op, num(op == SUB ? 0 : 1), acc);
  while (iscons(a)) acc = arith(op, acc, narg(&a, who));
  return acc;
}
PRIM(p_add) { return fold(a, ADD, "+"); }
PRIM(p_sub) { return fold(a, SUB, "-"); }
PRIM(p_mul) { return fold(a, MUL, "*"); }
PRIM(p_div) { return fold(a, DIV, "/"); }

/* x = y * (quot x y) + (mod x y) with 0 <= (mod x y) < |y| */
static V *int_arg(V **a, const char *who) {
  V *x = arg(a, who);
  if (!isint(x)) die("%s: expected an integer, got %s", who, tname(x));
  return x;
}
PRIM(p_quot) {
  V *vx = int_arg(&a, "quot"), *vy = int_arg(&a, "quot");
  if (vx->t == T_BIG || vy->t == T_BIG || (vx->i == LONG_MIN && vy->i == -1)) {
    mpz_t px, qy, q;
    mpz_srcptr p = integer_operand(vx, px), d = integer_operand(vy, qy);
    int sign = mpz_sgn(d);
    if (!sign) die("division by zero");
    mpz_init(q);
    if (sign > 0) mpz_fdiv_q(q, p, d);
    else mpz_cdiv_q(q, p, d);
    return take_big(q);
  }
  long x = vx->i, y = vy->i;
  if (!y) die("division by zero");
  /* pairs with mod: x = y * (quot x y) + (mod x y), with mod non-negative */
  long q = x / y;
  return num(x % y >= 0 ? q : y > 0 ? q - 1 : q + 1);
}
PRIM(p_mod) {
  V *x = narg(&a, "mod"), *y = narg(&a, "mod");
  /* the result is never negative: 0 <= (mod x y) < |y| */
  if (!isint(x) || !isint(y)) {
    double r = fmod(num_dbl(x), num_dbl(y));
    return flt(r < 0 ? r + fabs(num_dbl(y)) : r);
  }
  if (x->t == T_BIG || y->t == T_BIG) {
    mpz_t px, qy, r;
    mpz_srcptr p = integer_operand(x, px), d = integer_operand(y, qy);
    if (!mpz_sgn(d)) die("division by zero");
    mpz_init(r);
    mpz_mod(r, p, d);
    return take_big(r);
  }
  if (!y->i) die("division by zero");
  if (y->i == -1) return num(0);
  long r = x->i % y->i;
  return num(r >= 0 ? r : y->i > 0 ? r + y->i : r - y->i);
}

/* numeric comparison chains: (< 1 2 3), mixing ints and floats freely */
int num_cmp(V *x, V *y) {
  if (x->t == T_INT && y->t == T_INT) return (x->i > y->i) - (x->i < y->i);
  if (x->t == T_BIG || y->t == T_BIG) {
    if (isint(x) && isint(y)) {
      if (x->t != T_BIG) return mpz_sgn(y->z) > 0 ? -1 : 1; /* a T_BIG is beyond any long */
      if (y->t != T_BIG) return mpz_sgn(x->z) > 0 ? 1 : -1;
      int c = mpz_cmp(x->z, y->z);
      return (c > 0) - (c < 0);
    }
    V *b = x->t == T_BIG ? x : y, *f = x->t == T_BIG ? y : x;
    if (isnan(f->d)) return 2;
    int c = mpz_cmp_d(b->z, f->d);
    c = (c > 0) - (c < 0);
    return b == x ? c : -c;
  }
  long double p = x->t == T_INT ? (long double)x->i : (long double)x->d;
  long double q = y->t == T_INT ? (long double)y->i : (long double)y->d;
  if (isnan(p) || isnan(q)) return 2; /* unordered: every relational chain fails */
  return (p > q) - (p < q);
}
static V *chain(V *a, const char *who, int lo, int hi) { /* each cmp must be in [lo, hi] */
  V *x = narg(&a, who);
  while (iscons(a)) {
    V *y = narg(&a, who);
    int c = num_cmp(x, y);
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
  if (isint(x)) return x;
  double d = fn(x->d);
  if (!isfinite(d)) die("%s: %s has no integer value", who, vstr(x));
  if (d >= (double)LONG_MIN && d < -(double)LONG_MIN) return num((long)d);
  mpz_t z;
  mpz_init_set_d(z, d);
  return take_big(z);
}
PRIM(p_int) { return to_int(a, trunc, "int"); }
PRIM(p_floor) { return to_int(a, floor, "floor"); }
PRIM(p_ceil) { return to_int(a, ceil, "ceil"); }
PRIM(p_round) { return to_int(a, round, "round"); }
PRIM(p_float) { return flt(num_dbl(narg(&a, "float"))); }

/* float math */
#define MATH1(name, fn) PRIM(name) { return flt(fn(num_dbl(narg(&a, #fn)))); }
MATH1(p_sqrt, sqrt)
MATH1(p_exp, exp)
PRIM(p_log) { /* a big integer may be beyond the range of a double */
  V *x = narg(&a, "log");
  if (x->t != T_BIG || mpz_sgn(x->z) <= 0) return flt(log(num_dbl(x)));
  long e;
  double d = mpz_get_d_2exp(&e, x->z);
  return flt(log(d) + (double)e * M_LN2);
}
MATH1(p_sin, sin)
MATH1(p_cos, cos)
MATH1(p_tan, tan)
MATH1(p_atan, atan)
PRIM(p_pow) {
  V *x = narg(&a, "pow"), *y = narg(&a, "pow");
  if (!isint(x) || !isint(y) || mpz_sgn_v(y) < 0) return flt(pow(num_dbl(x), num_dbl(y)));
  if (y->t == T_BIG) { /* only 0, 1 and -1 have powers this large */
    if (x->t == T_INT && (x->i == 0 || x->i == 1)) return x;
    if (x->t == T_INT && x->i == -1) return num(mpz_odd_p(y->z) ? -1 : 1);
    die("pow: exponent %s is too large", vstr(y));
  }
  if (x->t == T_INT) { /* exact integer power, by squaring while it fits */
    long r = 1, b = x->i, e = y->i, next;
    for (; e; e >>= 1) {
      if ((e & 1) && __builtin_mul_overflow(r, b, &next)) break;
      if (e & 1) r = next;
      if (e > 1 && __builtin_mul_overflow(b, b, &next)) break;
      if (e > 1) b = next;
    }
    if (!e) return num(r);
  }
  mpz_t z;
  mpz_init(z);
  get_mpz(z, x);
  mpz_pow_ui(z, z, (unsigned long)y->i);
  return take_big(z);
}

/* Modular arithmetic and integer roots for the math module. With longs,
 * products use 128-bit intermediates; otherwise GMP. Results are in [0, m). */
static V *modulus_arg(V **a, const char *who) {
  V *m = int_arg(a, who);
  if (mpz_sgn_v(m) <= 0) die("%s: the modulus must be positive, got %s", who, vstr(m));
  return m;
}
static long reduce(long x, long m) { long r = x % m; return r < 0 ? r + m : r; }
static long mulmod(long x, long y, long m) { return (long)((__int128)x * y % m); }
PRIM(p_mod_mul) {
  V *x = int_arg(&a, "mod-mul"), *y = int_arg(&a, "mod-mul"), *m = modulus_arg(&a, "mod-mul");
  if (x->t == T_INT && y->t == T_INT && m->t == T_INT)
    return num(mulmod(reduce(x->i, m->i), reduce(y->i, m->i), m->i));
  mpz_t p, q, n;
  mpz_inits(p, q, n, NULL);
  get_mpz(p, x); get_mpz(q, y); get_mpz(n, m);
  mpz_mul(p, p, q);
  mpz_mod(p, p, n);
  return take_big(p);
}
PRIM(p_mod_exp) {
  V *b = int_arg(&a, "mod-exp"), *e = int_arg(&a, "mod-exp"), *m = modulus_arg(&a, "mod-exp");
  if (mpz_sgn_v(e) < 0) die("mod-exp: the exponent must be non-negative, got %s", vstr(e));
  if (b->t == T_INT && e->t == T_INT && m->t == T_INT) {
    long r = 1 % m->i, x = reduce(b->i, m->i);
    for (long k = e->i; k; k >>= 1, x = mulmod(x, x, m->i))
      if (k & 1) r = mulmod(r, x, m->i);
    return num(r);
  }
  mpz_t x, k, n;
  mpz_inits(x, k, n, NULL);
  get_mpz(x, b); get_mpz(k, e); get_mpz(n, m);
  mpz_powm(x, x, k, n);
  return take_big(x);
}
PRIM(p_isqrt) { /* the largest r with r * r <= n */
  V *n = int_arg(&a, "isqrt");
  if (mpz_sgn_v(n) < 0) die("isqrt: negative argument %s", vstr(n));
  mpz_t z;
  mpz_init(z);
  get_mpz(z, n);
  mpz_sqrt(z, z);
  return take_big(z);
}

void init_prim_num(void) {
  defprim("%mod-mul", p_mod_mul); defprim("%mod-exp", p_mod_exp); defprim("%isqrt", p_isqrt);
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
