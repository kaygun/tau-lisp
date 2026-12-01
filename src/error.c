/* Raised values, protected calls, and cleanup. */
#include "tau_internal.h"

#include <setjmp.h>
#include <stdlib.h>

int eval_depth, value_depth;

/* ---------- errors ----------
 * An error is a value: a message string from die (and the error function), or
 * any value given to throw. Raising one jumps to the innermost handler (try,
 * unwind-protect, or the top level, which prints it). */
static jmp_buf *errjmp;
V *errval;
_Noreturn void raise_value(V *v) {
  errval = v;
  fflush(current_out());
  if (errjmp) longjmp(*errjmp, 1);
  fprintf(stderr, "error: %s\n", v->t == T_STR ? v->str : tname(v)); /* no handler yet */
  exit(1);
}
_Noreturn void vdie(const char *fmt, va_list ap) {
  char *msg;
  if (vasprintf(&msg, fmt ? fmt : "error", ap) < 0) msg = NULL;
  V *s = mkstr(GC_STRDUP(msg ? msg : "out of memory"));
  free(msg);
  raise_value(s);
}
_Noreturn void die(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vdie(fmt, ap);
}

int protect(V *(*fn)(void *), void *ctx, V **r) {
  jmp_buf jb, *saved = errjmp;
  int saved_depth = eval_depth, saved_value_depth = value_depth;
  errjmp = &jb;
  if (setjmp(jb)) {
    errjmp = saved;
    eval_depth = saved_depth;
    value_depth = saved_value_depth;
    return 0;
  }
  *r = fn(ctx);
  errjmp = saved;
  return 1;
}

V *protect_cleanup(V *(*body)(void *), void *ctx, V *(*cleanup)(void *), void *cleanup_ctx) {
  V *r;
  int ok = protect(body, ctx, &r);
  V *err = errval;
  cleanup(cleanup_ctx);
  if (!ok) raise_value(err);
  return r;
}
