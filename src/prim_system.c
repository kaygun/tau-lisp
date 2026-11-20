/* Time, pseudo-random numbers, and POSIX regular expressions. */
#include "tau.h"

#include <regex.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

PRIM(p_random) {
  (void)a;
  return flt((double)random() / 2147483648.0);
}
static long random_below(long n) {
  if (n <= 0 || n > 2147483647L) die("random: bound must be from 1 to 2147483647");
  /* Rejection avoids modulo bias over random()'s 31-bit range. */
  long limit = 2147483648L - (2147483648L % n), r;
  do r = random(); while (r >= limit);
  return r % n;
}
PRIM(p_random_int) {
  long n = iarg(&a, "%random-int");
  return num(random_below(n));
}
PRIM(p_random_shuffle) { /* Fisher-Yates, into a fresh vector */
  V *c = arg(&a, "%random-shuffle");
  V *v = c->t == T_VEC ? vcopy(c, c->vec.n) : from_list(T_VEC, seq(c));
  for (int i = v->vec.n; i > 1; i--) {
    long j = random_below(i);
    V *tmp = v->vec.e[i - 1]; v->vec.e[i - 1] = v->vec.e[j]; v->vec.e[j] = tmp;
  }
  return v;
}
PRIM(p_random_seed) {
  srandom((unsigned int)iarg(&a, "%random-seed"));
  return NIL;
}

static double seconds(clockid_t id, const char *who) {
  struct timespec ts;
  if (clock_gettime(id, &ts) != 0) die("%s: clock_gettime failed", who);
  return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}
PRIM(p_time_now) { (void)a; return flt(seconds(CLOCK_REALTIME, "%time-now")); }
PRIM(p_time_monotonic) { (void)a; return flt(seconds(CLOCK_MONOTONIC, "%time-monotonic")); }
PRIM(p_time_sleep) {
  V *x = arg(&a, "%time-sleep");
  if (!isnum(x)) die("time-sleep: expected a number, got %s", tname(x));
  double d = x->t == T_FLT ? x->d : (double)x->i;
  double whole;
  double fraction = modf(d, &whole);
  double max_seconds = sizeof(time_t) <= sizeof(int) ? 2147483647.0 : 1.0e12;
  if (!isfinite(d) || d < 0 || d > max_seconds)
    die("time-sleep: duration must be finite, non-negative, and in range");
  struct timespec req = {(time_t)whole, (long)(fraction * 1000000000.0)};
  if (req.tv_nsec >= 1000000000L) { req.tv_sec++; req.tv_nsec = 0; }
  while (nanosleep(&req, &req) != 0) if (errno != EINTR) die("time-sleep: nanosleep failed");
  return NIL;
}

static void compile_regex(regex_t *re, const char *pattern, const char *who) {
  int e = regcomp(re, pattern, REG_EXTENDED);
  if (e) {
    char msg[256]; regerror(e, re, msg, sizeof msg);
    die("%s: %s", who, msg);
  }
}

static V *match_groups(regex_t *re, const char *s, size_t offset, regmatch_t *m, size_t n) {
  if (regexec(re, s + offset, n, m, offset ? REG_NOTBOL : 0) != 0) return NIL;
  V *out = coll(T_VEC, 0);
  for (size_t i = 0; i < n; i++) {
    if (m[i].rm_so < 0) out = vec_push(out, NIL);
    else {
      size_t start = offset + (size_t)m[i].rm_so, end = offset + (size_t)m[i].rm_eo;
      char *part = GC_MALLOC_ATOMIC(end - start + 1);
      memcpy(part, s + start, end - start); part[end - start] = 0;
      out = vec_push(out, str(part));
    }
  }
  return out;
}

PRIM(p_regex_find) {
  const char *pattern = sarg(&a, "%regex-find"), *s = sarg(&a, "%regex-find");
  regex_t re;
  compile_regex(&re, pattern, "%regex-find");
  size_t n = re.re_nsub + 1;
  regmatch_t *m = GC_MALLOC(sizeof(*m) * n);
  V *result = match_groups(&re, s, 0, m, n);
  regfree(&re);
  return result;
}
PRIM(p_regex_matches) {
  const char *pattern = sarg(&a, "%regex-matches"), *s = sarg(&a, "%regex-matches");
  regex_t re;
  compile_regex(&re, pattern, "%regex-matches");
  regmatch_t m;
  V *result = boolv(regexec(&re, s, 1, &m, 0) == 0);
  regfree(&re);
  return result;
}
static void append_bytes(char **buf, size_t *used, size_t *cap, const char *s, size_t n) {
  if (*used + n + 1 > *cap) {
    size_t next = *cap;
    while (*used + n + 1 > next) next *= 2;
    char *grown = GC_MALLOC_ATOMIC(next);
    memcpy(grown, *buf, *used);
    *buf = grown;
    *cap = next;
  }
  memcpy(*buf + *used, s, n);
  *used += n;
}
PRIM(p_regex_replace) {
  const char *pattern = sarg(&a, "%regex-replace"), *s = sarg(&a, "%regex-replace");
  const char *replacement = sarg(&a, "%regex-replace");
  regex_t re;
  compile_regex(&re, pattern, "%regex-replace");
  size_t cap = 64, used = 0, offset = 0, slen = strlen(s), rlen = strlen(replacement);
  char *out = GC_MALLOC_ATOMIC(cap);
  regmatch_t m;
  while (regexec(&re, s + offset, 1, &m, offset ? REG_NOTBOL : 0) == 0) {
    size_t start = offset + (size_t)m.rm_so, end = offset + (size_t)m.rm_eo;
    append_bytes(&out, &used, &cap, s + offset, start - offset);
    append_bytes(&out, &used, &cap, replacement, rlen);
    offset = end;
    if (start == end) {
      if (offset < slen) {
        append_bytes(&out, &used, &cap, s + offset, 1);
        offset++;
      } else break;
    }
  }
  append_bytes(&out, &used, &cap, s + offset, slen - offset);
  out[used] = 0;
  regfree(&re);
  return str(out);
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
