/* The embedding API (tau.h), used as a host program would: only the
 * public header, linked against libtau (static or shared). */
#include "tau.h"

#include <gc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct { int values, errors; double last; } StreamResult;
static void stream_result(tau_val *value, const char *error, void *ctx) {
  StreamResult *r = (StreamResult *)ctx;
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

/* Context-carrying host primitive: increments *counter by optional delta. */
static tau_val *host_bump(tau_val *args, void *ctx) {
  int *counter = (int *)ctx;
  long delta = 1;
  if (tau_is_pair(args) && !tau_to_int(tau_car(args), &delta))
    tau_error("host-bump: expected integer");
  *counter += (int)delta;
  return tau_int(*counter);
}

/* Host primitive that throws a structured Lisp map. */
static tau_val *host_throw_map(tau_val *args) {
  (void)args;
  tau_val *m = tau_map_put(tau_map_new(), tau_keyword("code"), tau_int(404));
  tau_throw(m);
}

typedef struct { int id; int *finalized_count; } HostObj;
static void host_obj_finalize(void *ptr) {
  HostObj *o = (HostObj *)ptr;
  if (o && o->finalized_count) (*o->finalized_count)++;
  free(o);
}

static tau_val *host_obj_id(tau_val *args) {
  HostObj *o = (HostObj *)tau_userdata_ptr(tau_car(args), "host-obj");
  if (!o) tau_error("host-obj-id: expected host-obj userdata");
  return tau_int(o->id);
}

static void check_error_boundaries(void) {
  tau_clear_error();
  CHECK(tau_eval(tau_read("(recur 1)")) == NULL);
  CHECK(tau_last_error_val() && tau_is_string(tau_last_error_val()));
  tau_val *deep = tau_nil();
  for (int i = 0; i < 20000; i++) deep = tau_vec_push(tau_vec_new(), deep);
  CHECK(tau_to_text(deep, true) == NULL && strstr(tau_last_error(), "nesting"));
  tau_define("deep-value", deep);
  CHECK(tau_eval_string("(throw deep-value)") == NULL);
  CHECK(tau_last_error_val() == deep && strstr(tau_last_error(), "nested too deeply"));
}

int main(void) {
  /* Pre-init checks: should fail cleanly instead of crashing. */
  CHECK(!tau_is_initialized());
  CHECK(strcmp(tau_version(), TAU_VERSION_STRING) == 0);
  CHECK(tau_eval_string("(+ 1 2)") == NULL);
  CHECK(strstr(tau_last_error(), "tau_init") != NULL);
  CHECK(tau_read("(+ 1 2)") == NULL);
  CHECK(tau_load_file("/nonexistent.tl") == NULL);

  /* NULL safety on predicates and accessors */
  CHECK(!tau_is_nil(NULL));
  CHECK(!tau_is_true(NULL));
  CHECK(!tau_is_bool(NULL));
  CHECK(!tau_is_pair(NULL));
  CHECK(!tau_is_number(NULL));
  CHECK(!tau_is_int(NULL));
  CHECK(!tau_is_float(NULL));
  CHECK(!tau_is_string(NULL));
  CHECK(!tau_is_symbol(NULL));
  CHECK(!tau_is_keyword(NULL));
  CHECK(!tau_is_vector(NULL));
  CHECK(!tau_is_map(NULL));
  CHECK(!tau_is_set(NULL));
  CHECK(!tau_is_fn(NULL));
  CHECK(!tau_is_userdata(NULL, NULL));
  CHECK(tau_to_double(NULL) == 0.0);
  CHECK(tau_string_value(NULL) == NULL);
  CHECK(tau_to_text(NULL, true) == NULL);
  CHECK(!tau_to_int(NULL, NULL));
  CHECK(tau_list_len(NULL) == 0);
  CHECK(tau_vec_len(NULL) == 0);
  CHECK(tau_map_len(NULL) == 0);
  CHECK(tau_set_len(NULL) == 0);

  CHECK(tau_init());
  CHECK(tau_is_initialized());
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
  CHECK(tau_is_bool(tau_bool(true)) && tau_is_true(tau_bool(true)));
  CHECK(tau_is_bool(tau_bool(false)) && tau_is_nil(tau_bool(false)));
  CHECK(tau_is_nil(tau_eval_string("")));         /* no forms */
  CHECK(tau_eval(tau_read("")) != NULL && tau_is_nil(tau_eval(tau_read(""))));

  /* integers, floats, strings, symbols, keywords, equality */
  long iv = 0;
  CHECK(tau_to_int(tau_int(123456), &iv) && iv == 123456);
  CHECK(!tau_to_int(tau_float(1.5), &iv));
  CHECK(tau_is_float(tau_float(1.5)));
  tau_val *bigv = tau_eval_string("123456789012345678901234567890");
  CHECK(tau_is_int(bigv) && !tau_to_int(bigv, &iv)); /* too big for long */
  tau_val *sn = tau_string_n("abcdef", 3);
  CHECK(tau_is_string(sn) && strcmp(tau_string_value(sn), "abc") == 0);
  tau_val *sym = tau_symbol("foo");
  tau_val *kw1 = tau_keyword("bar");
  tau_val *kw2 = tau_keyword(":bar");
  CHECK(tau_is_symbol(sym) && !tau_is_keyword(sym) && strcmp(tau_string_value(sym), "foo") == 0);
  CHECK(tau_is_keyword(kw1) && tau_equal(kw1, kw2) && strcmp(tau_string_value(kw1), ":bar") == 0);
  CHECK(tau_equal(tau_eval_string("'(1 2 3)"), tau_eval_string("(list 1 2 3)")));
  CHECK(!tau_equal(tau_int(1), tau_float(1.0)));

  /* vectors */
  tau_val *elems[3] = {tau_int(10), tau_int(20), tau_int(30)};
  tau_val *vec = tau_vec_from(elems, 3);
  CHECK(tau_is_vector(vec) && tau_vec_len(vec) == 3);
  CHECK(tau_to_int(tau_vec_get(vec, 1), &iv) && iv == 20);
  CHECK(tau_vec_get(vec, 3) == NULL);
  tau_val *vec2 = tau_vec_push(vec, tau_int(40));
  CHECK(tau_vec_len(vec) == 3 && tau_vec_len(vec2) == 4); /* persistent */
  CHECK(tau_to_int(tau_vec_get(vec2, 3), &iv) && iv == 40);

  /* maps */
  tau_val *m = tau_map_new();
  m = tau_map_put(m, tau_keyword("a"), tau_int(1));
  m = tau_map_put(m, tau_keyword("b"), tau_int(2));
  CHECK(tau_is_map(m) && tau_map_len(m) == 2);
  CHECK(tau_to_int(tau_map_get(m, tau_keyword("a")), &iv) && iv == 1);
  CHECK(tau_map_get(m, tau_keyword("missing")) == NULL);
  CHECK(tau_list_len(tau_map_entries(m)) == 2);
  tau_val *m2 = tau_map_del(m, tau_keyword("a"));
  CHECK(tau_map_len(m) == 2 && tau_map_len(m2) == 1 && tau_map_get(m2, tau_keyword("a")) == NULL);

  /* sets */
  tau_val *st = tau_set_add(tau_set_add(tau_set_new(), tau_int(5)), tau_int(6));
  CHECK(tau_is_set(st) && tau_set_len(st) == 2);
  CHECK(tau_set_has(st, tau_int(5)) && !tau_set_has(st, tau_int(7)));
  tau_val *st2 = tau_set_del(st, tau_int(5));
  CHECK(tau_set_len(st) == 2 && tau_set_len(st2) == 1 && !tau_set_has(st2, tau_int(5)));

  /* errors come back as NULL with a message and raw value, and evaluation goes on */
  CHECK(tau_eval_string("(error \"boom \" 42)") == NULL);
  CHECK(strstr(tau_last_error(), "boom 42") != NULL);
  CHECK(tau_last_error_val() != NULL && tau_is_string(tau_last_error_val()));
  tau_clear_error();
  CHECK(tau_last_error_val() == NULL);
  CHECK(tau_eval_string("(+ 1") == NULL);          /* syntax error */
  CHECK(tau_read("(a b") == NULL);
  CHECK(tau_eval_string("(undefined-fn 1)") == NULL);
  CHECK(num_of("(try (error \"x\") (catch m 5))") == 5);
  CHECK(num_of("(+ 2 2)") == 4);

  /* tau_throw structured error + tau_last_error_val */
  tau_defprim("host-throw-map", host_throw_map);
  CHECK(tau_eval_string("(host-throw-map)") == NULL);
  tau_val *ev = tau_last_error_val();
  CHECK(tau_is_map(ev) && tau_to_int(tau_map_get(ev, tau_keyword("code")), &iv) && iv == 404);
  CHECK(num_of("(try (host-throw-map) (catch {:code c} c))") == 404);

  /* read once, evaluate many times */
  tau_val *form = tau_read("(* x 2)");
  CHECK(form != NULL);
  CHECK(tau_to_double(tau_eval(form)) == 20);
  tau_define("x", tau_int(21));
  CHECK(tau_to_double(tau_eval(form)) == 42);
  CHECK(tau_global("no-such-name") == NULL);

  /* tau_call + tau_is_fn */
  tau_val *sq_fn = tau_global("sq");
  CHECK(tau_is_fn(sq_fn));
  tau_val *call_args[1] = {tau_int(9)};
  tau_val *sq_res = tau_call(sq_fn, 1, call_args);
  CHECK(sq_res && tau_to_int(sq_res, &iv) && iv == 81);

  /* host primitives, context-carrying primitives, errors raised in them, and callbacks */
  tau_defprim("host-sum", host_sum);
  CHECK(tau_is_fn(tau_global("host-sum")));
  CHECK(num_of("(host-sum 1 2 3.5)") == 6.5);
  CHECK(num_of("(foldl + 0 (map (host-sum _ 1) [1 2 3]))") == 9);
  CHECK(tau_eval_string("(host-sum 1 \"a\")") == NULL);
  CHECK(strstr(tau_last_error(), "host-sum: expected a number") != NULL);
  CHECK(num_of("(try (host-sum :k) (catch m 7))") == 7); /* tau code can catch host errors */
  tau_defprim("host-call", host_call);
  CHECK(num_of("(host-call (lambda (n) (* n 3)) 5)") == 15);
  CHECK(tau_eval_string("(host-call (lambda (n) (error \"inner\")) 5)") == NULL);
  CHECK(strstr(tau_last_error(), "inner") != NULL);

  int counter = 10;
  tau_defprim_ctx("host-bump", host_bump, &counter);
  CHECK(num_of("(host-bump)") == 11);
  CHECK(num_of("(host-bump 5)") == 16);
  CHECK(counter == 16);
  tau_val *anon_bump = tau_make_prim("anon-bump", host_bump, &counter);
  CHECK(tau_is_fn(anon_bump));
  CHECK(tau_to_int(tau_call(anon_bump, 0, NULL), &iv) && iv == 17);

  /* opaque host userdata + type tags + GC finalizer */
  int finalized = 0;
  HostObj *obj = (HostObj *)malloc(sizeof *obj);
  obj->id = 77;
  obj->finalized_count = &finalized;
  tau_val *ud = tau_userdata("host-obj", obj, host_obj_finalize);
  CHECK(tau_is_userdata(ud, NULL));
  CHECK(tau_is_userdata(ud, "host-obj"));
  CHECK(!tau_is_userdata(ud, "other-tag"));
  CHECK(strcmp(tau_userdata_tag(ud), "host-obj") == 0);
  CHECK(tau_userdata_ptr(ud, "host-obj") == obj);
  CHECK(tau_userdata_ptr(ud, "other-tag") == NULL);
  CHECK(strcmp(tau_to_text(ud, true), "#<userdata host-obj>") == 0);
  tau_define("my-obj", ud);
  tau_defprim("host-obj-id", host_obj_id);
  CHECK(tau_equal(tau_eval_string("(type my-obj)"), tau_keyword("userdata")));
  CHECK(num_of("(host-obj-id my-obj)") == 77);
  CHECK(tau_eval_string("(host-obj-id 42)") == NULL);

  /* output redirection */
  char *captured = NULL;
  size_t captured_len = 0;
  FILE *mem = open_memstream(&captured, &captured_len);
  CHECK(mem != NULL);
  if (mem) {
    tau_set_output(mem);
    CHECK(tau_get_output() == mem);
    CHECK(tau_eval_string("(println \"hello\" 123)") != NULL);
    CHECK(tau_eval_string("(print \"q\")") != NULL);
    tau_set_output(NULL);
    CHECK(tau_get_output() == stdout);
    fclose(mem);
    CHECK(strcmp(captured, "hello 123\n\"q\"\n") == 0);
    free(captured);
  }

  /* recursion depth & malformed special form hardening */
  CHECK(tau_eval_string("(defun inf (n) (+ 1 (inf n))) (inf 0)") == NULL);
  CHECK(strstr(tau_last_error(), "recursion depth") != NULL);
  CHECK(num_of("(+ 10 20)") == 30); /* interpreter remains healthy after depth error */
  CHECK(tau_eval_string("(quote)") == NULL);
  CHECK(tau_eval_string("(if)") == NULL);
  CHECK(tau_eval_string("(if t)") == NULL);
  CHECK(tau_eval_string("(let)") == NULL);
  CHECK(tau_eval_string("(lambda)") == NULL);
  CHECK(tau_eval_string("(lambda f)") == NULL);
  CHECK(tau_eval_string("(def)") == NULL);
  CHECK(tau_eval_string("(def a)") == NULL);
  CHECK(tau_eval_string("(match)") == NULL);
  CHECK(tau_eval_string("(match 1 2)") == NULL);
  CHECK(tau_read("'") == NULL);
  CHECK(tau_read("`") == NULL);
  CHECK(tau_read(",") == NULL);
  CHECK(tau_read(",@") == NULL);
  CHECK(tau_read("\"\\") == NULL);

  /* a pinned value survives collections while only malloc'd memory holds it */
  tau_pin **pins = (tau_pin **)malloc(100 * sizeof *pins);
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
    StreamResult result = {0, 0, 0.0};
    tau_eval_stream(stream, stream_result, &result);
    fclose(stream);
    CHECK(result.values == 2 && result.errors == 1 && result.last == 9);
  }

  check_error_boundaries();
  printf("embed: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
