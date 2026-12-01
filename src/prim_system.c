/* Time, pseudo-random numbers, and POSIX regular expressions. */
#include "tau_internal.h"

#include <limits.h>

#include <regex.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

PRIM(p_random) {
  return flt((double)random() / 2147483648.0);
}
static long random_below(long n, const char *who) {
  if (n <= 0 || n > 2147483647L) die("%s: bound must be from 1 to 2147483647", who);
  /* Rejection avoids modulo bias over random()'s 31-bit range. */
  long limit = 2147483648L - (2147483648L % n), r;
  do r = random(); while (r >= limit);
  return r % n;
}
PRIM(p_random_int) {
  return num(random_below(iarg(&a, "random-int"), "random-int"));
}
PRIM(p_random_shuffle) { /* Fisher-Yates, into a fresh vector */
  V *c = arg(&a, "shuffle");
  V *v = c->t == T_VEC ? vec_suffix(c, 0) : from_list(T_VEC, seq(c));
  for (int i = v->vec.n; i > 1; i--) {
    long j = random_below(i, "shuffle");
    V *tmp = v->vec.e[i - 1]; v->vec.e[i - 1] = v->vec.e[j]; v->vec.e[j] = tmp;
  }
  return v;
}
PRIM(p_random_seed) {
  srandom((unsigned int)iarg(&a, "seed!"));
  return NIL;
}

static double seconds(clockid_t id, const char *who) {
  struct timespec ts;
  if (clock_gettime(id, &ts) != 0) die("%s: clock_gettime failed", who);
  return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}
PRIM(p_time_now) { return flt(seconds(CLOCK_REALTIME, "now")); }
PRIM(p_time_monotonic) { return flt(seconds(CLOCK_MONOTONIC, "monotonic")); }
PRIM(p_time_sleep) {
  V *x = arg(&a, "sleep");
  if (!isnum(x)) die("sleep: expected a number, got %s", tname(x));
  double d = num_dbl(x);
  double whole;
  double fraction = modf(d, &whole);
  double max_seconds = sizeof(time_t) <= sizeof(int) ? 2147483647.0 : 1.0e12;
  if (!isfinite(d) || d < 0 || d > max_seconds)
    die("sleep: duration must be finite, non-negative, and in range");
  struct timespec req = {(time_t)whole, (long)(fraction * 1000000000.0)};
  if (req.tv_nsec >= 1000000000L) { req.tv_sec++; req.tv_nsec = 0; }
  while (nanosleep(&req, &req) != 0) if (errno != EINTR) die("sleep: nanosleep failed");
  return NIL;
}

/* Take the arguments of a regex primitive, the pattern, the string and (if
 * replacement is not NULL) a replacement, all before compiling the pattern
 * into re, which the caller frees. Returns the string. */
static const char *regex_args(V **a, regex_t *re, const char **replacement, const char *who) {
  const char *pattern = sarg(a, who), *s = sarg(a, who);
  if (replacement) *replacement = sarg(a, who);
  int e = regcomp(re, pattern, REG_EXTENDED);
  if (e) {
    char msg[256];
    regerror(e, re, msg, sizeof msg);
    die("%s: %s", who, msg);
  }
  return s;
}

/* (find pattern s): [match group ...] for the first match, with nil for a
 * group that did not take part; or nil if there is no match */
PRIM(p_regex_find) {
  regex_t re;
  const char *s = regex_args(&a, &re, NULL, "find");
  size_t n = re.re_nsub + 1;
  if (n > INT_MAX) { regfree(&re); die("find: too many capture groups"); }
  regmatch_t *m = GC_MALLOC_ATOMIC(sizeof(*m) * n);
  V *out = NIL;
  if (regexec(&re, s, n, m, 0) == 0) {
    out = coll(T_VEC, (int)n);
    for (size_t i = 0; i < n; i++)
      out->vec.e[i] = m[i].rm_so < 0 ? NIL : strn(s + m[i].rm_so, (size_t)(m[i].rm_eo - m[i].rm_so));
  }
  regfree(&re);
  return out;
}
PRIM(p_regex_matches) {
  regex_t re;
  const char *s = regex_args(&a, &re, NULL, "matches?");
  V *result = boolv(regexec(&re, s, 0, NULL, 0) == 0);
  regfree(&re);
  return result;
}
PRIM(p_regex_replace) { /* (replace pattern s new): every match, replaced by the literal new */
  regex_t re;
  const char *replacement, *s = regex_args(&a, &re, &replacement, "replace");
  char *buf;
  size_t len, offset = 0, slen = strlen(s);
  FILE *out = open_memstream(&buf, &len);
  for (;;) {
    regmatch_t m;
    int flags = offset ? REG_NOTBOL : 0;
#ifdef REG_STARTEND
    /* Bounded searches avoid rescanning the whole suffix for its length. */
    size_t remaining = slen - offset;
    regoff_t bound = (regoff_t)remaining;
    if (bound >= 0 && (size_t)bound == remaining) {
      m = (regmatch_t){.rm_so = 0, .rm_eo = bound};
      flags |= REG_STARTEND;
    }
#endif
    if (regexec(&re, s + offset, 1, &m, flags) != 0) break;
    size_t start = offset + (size_t)m.rm_so, end = offset + (size_t)m.rm_eo;
    fwrite(s + offset, 1, start - offset, out);
    fputs(replacement, out);
    offset = end;
    if (start == end) { /* an empty match: copy one byte so the search moves on */
      if (offset == slen) break;
      fputc(s[offset++], out);
    }
  }
  fputs(s + offset, out);
  fclose(out);
  regfree(&re);
  return take_str(buf);
}

void init_prim_system(void) {
  defprim("%random", p_random); defprim("%random-int", p_random_int); defprim("%random-seed", p_random_seed);
  defprim("%random-shuffle", p_random_shuffle);
  defprim("%time-now", p_time_now); defprim("%time-monotonic", p_time_monotonic); defprim("%time-sleep", p_time_sleep);
  defprim("%regex-find", p_regex_find); defprim("%regex-matches?", p_regex_matches); defprim("%regex-replace", p_regex_replace);
  struct timespec seed;
  if (clock_gettime(CLOCK_REALTIME, &seed) == 0)
    srandom((unsigned int)(seed.tv_sec ^ seed.tv_nsec ^ getpid()));
  else
    srandom((unsigned int)time(NULL));
}
