/* The embedding API (tau_embed.h), used as a host program would: only the
 * public header, linked against libtau.a. */
#include "tau_embed.h"

#include <gc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct { int values, errors; double last; } StreamResult;
static void stream_result(tau_val *value, const char *error, void *ctx) {
  StreamResult *r = ctx;
  if (error) { r->errors++; return; }
  r->values++;
  r->last = tau_to_double(value);
}

static double num_of(const char *src) {
  tau_val *v = tau_eval_string(src);
  return v && tau_is_number(v) ? tau_to_double(v) : NAN;
}

/* (host-sum x ...) : the sum of numbers, an error for anything else */
static tau_val *host_sum(tau_val *args) {
  double s = 0;
  for (; tau_is_pair(args); args = tau_cdr(args)) {
    tau_val *x = tau_car(args);
    if (!tau_is_number(x)) tau_error("host-sum: expected a number, got %s", tau_to_text(x, true));
    s += tau_to_double(x);
  }
  return tau_float(s);
}

/* (host-call f x) : calls back into tau-lisp */
static tau_val *host_call(tau_val *args) {
  tau_val *r = tau_apply(tau_car(args), tau_cdr(args));
  if (!r) tau_error("host-call: %s", tau_last_error());
  return r;
}

int main(void) {
  CHECK(tau_init());
  CHECK(tau_init()); /* a second call is a no-op */

  /* evaluation and values */
  CHECK(num_of("(+ 1 2)") == 3);
  CHECK(num_of("(def x 10) (* x x)") == 100);     /* several forms: the last value */
  CHECK(num_of("(defun sq (n) (* n n)) (sq 7)") == 49);
  CHECK(num_of("(defmacro twice (e) `(+ ,e ,e)) (twice 4)") == 8); /* a macro applies to later forms */
  CHECK(num_of("0.1") == 0.1);
  CHECK(num_of("(/ 1.0 4)") == 0.25);
  tau_val *s = tau_eval_string("(str \"a\" 1)");
  CHECK(s && tau_is_string(s) && strcmp(tau_string_value(s), "a1") == 0);
  CHECK(strcmp(tau_to_text(tau_eval_string("\"q\""), true), "\"q\"") == 0);
  CHECK(strcmp(tau_to_text(tau_eval_string("\"q\""), false), "q") == 0);
  CHECK(tau_is_nil(tau_eval_string("(if (> 1 2) 1 nil)")));
  CHECK(tau_is_true(tau_eval_string("(> 2 1)")));
  CHECK(tau_is_nil(tau_eval_string("")));         /* no forms */

  /* errors come back as NULL with a message, and evaluation goes on */
  CHECK(tau_eval_string("(error \"boom \" 42)") == NULL);
  CHECK(strstr(tau_last_error(), "boom 42") != NULL);
  CHECK(tau_eval_string("(+ 1") == NULL);          /* syntax error */
  CHECK(tau_read("(a b") == NULL);
  CHECK(tau_eval_string("(undefined-fn 1)") == NULL);
  CHECK(num_of("(try (error \"x\") (catch m 5))") == 5);
  CHECK(num_of("(+ 2 2)") == 4);

  /* read once, evaluate many times */
  tau_val *form = tau_read("(* x 2)");
  CHECK(form != NULL);
  CHECK(tau_to_double(tau_eval(form)) == 20);
  tau_define("x", tau_int(21));
  CHECK(tau_to_double(tau_eval(form)) == 42);
  CHECK(tau_global("no-such-name") == NULL);

  /* host primitives, errors raised in them, and callbacks */
  tau_defprim("host-sum", host_sum);
  CHECK(num_of("(host-sum 1 2 3.5)") == 6.5);
  CHECK(num_of("(foldl + 0 (map (host-sum _ 1) [1 2 3]))") == 9);
  CHECK(tau_eval_string("(host-sum 1 \"a\")") == NULL);
  CHECK(strstr(tau_last_error(), "host-sum: expected a number") != NULL);
  CHECK(num_of("(try (host-sum :k) (catch m 7))") == 7); /* tau code can catch host errors */
  tau_defprim("host-call", host_call);
  CHECK(num_of("(host-call (lambda (n) (* n 3)) 5)") == 15);
  CHECK(tau_eval_string("(host-call (lambda (n) (error \"inner\")) 5)") == NULL);
  CHECK(strstr(tau_last_error(), "inner") != NULL);

  /* a pinned value survives collections while only malloc'd memory holds it */
  tau_pin **pins = malloc(100 * sizeof *pins);
  for (int i = 0; i < 100; i++) {
    char src[64];
    snprintf(src, sizeof src, "(lambda (n) (+ n %d))", i);
    pins[i] = tau_pin_val(tau_eval_string(src));
  }
  for (int round = 0; round < 3; round++) {
    tau_eval_string("(foldl (lambda (acc i) (conj acc (str i))) [] (range 20000))"); /* garbage */
    GC_gcollect();
  }
  int ok = 1;
  for (int i = 0; i < 100; i++) {
    tau_val *r = tau_apply(tau_pinned(pins[i]), tau_cons(tau_int(1), tau_nil()));
    ok &= r && tau_to_double(r) == i + 1;
    tau_unpin(pins[i]);
  }
  free(pins);
  CHECK(ok);
  tau_unpin(NULL);

  /* modules */
  CHECK(num_of("(import (gcd :from math)) (gcd 12 18)") == 6);
  CHECK(tau_eval_string("(import (nope :from no-such-module))") == NULL);
  CHECK(tau_load_file("/nonexistent/file.tl") == NULL);

  /* The library stream runner reports one error and resumes on the next line. */
  FILE *stream = tmpfile();
  CHECK(stream != NULL);
  if (stream) {
    fputs("(+ 1 2)\n(error \"stream failure\")\n(+ 4 5)\n", stream);
    rewind(stream);
    StreamResult result = {0};
    tau_eval_stream(stream, stream_result, &result);
    fclose(stream);
    CHECK(result.values == 2 && result.errors == 1 && result.last == 9);
  }

  printf("embed: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
