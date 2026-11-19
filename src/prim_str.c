/* format, and the string primitives behind the string module (lib/string.tl).
 * Strings are byte strings: lower and upper change ASCII letters only, and
 * indices count bytes. */
#include "tau.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *sarg(V **a, const char *who) {
  V *s = arg(a, who);
  if (s->t != T_STR) die("%s: expected a string, got %s", who, tname(s));
  return s->str;
}
static V *substr(const char *s, size_t n) { /* a new string of the first n bytes of s */
  char *b = GC_MALLOC_ATOMIC(n + 1);
  memcpy(b, s, n);
  b[n] = 0;
  return str(b);
}

/* (%str-split s [sep]): on runs of whitespace (ignoring it at the ends) without
 * sep, as Python's split(); on each occurrence of sep with it */
PRIM(p_split) {
  const char *s = sarg(&a, "split");
  V *head = NIL, **t = &head;
  if (!iscons(a)) {
    for (;;) {
      while (isspace((unsigned char)*s)) s++;
      if (!*s) return head;
      const char *e = s;
      while (*e && !isspace((unsigned char)*e)) e++;
      t = push(t, substr(s, (size_t)(e - s)));
      s = e;
    }
  }
  const char *sep = sarg(&a, "split");
  size_t k = strlen(sep);
  if (!k) die("split: empty separator");
  for (const char *e; (e = strstr(s, sep)); s = e + k) t = push(t, substr(s, (size_t)(e - s)));
  push(t, str(s));
  return head;
}

/* (%str-strip s which [chars]): which is 1 for the left, 2 for the right, 3 for
 * both; chars defaults to whitespace */
PRIM(p_strip) {
  const char *s = sarg(&a, "strip");
  long which = iarg(&a, "strip");
  const char *set = iscons(a) ? sarg(&a, "strip") : " \t\n\r\f\v";
  const char *e = s + strlen(s);
  if (which & 1) while (*s && strchr(set, *s)) s++;
  if (which & 2) while (e > s && strchr(set, e[-1])) e--;
  return substr(s, (size_t)(e - s));
}

static V *map_chars(V *a, const char *who, int (*f)(int)) {
  const char *s = sarg(&a, who);
  V *r = substr(s, strlen(s));
  for (char *c = (char *)r->str; *c; c++) *c = (char)f((unsigned char)*c);
  return r;
}
PRIM(p_lower) { return map_chars(a, "lower", tolower); }
PRIM(p_upper) { return map_chars(a, "upper", toupper); }

PRIM(p_replace) { /* (%str-replace s old new): every occurrence of old */
  const char *s = sarg(&a, "replace"), *old = sarg(&a, "replace"), *new = sarg(&a, "replace");
  size_t k = strlen(old);
  if (!k) die("replace: empty string to replace");
  char *buf;
  size_t len;
  FILE *out = open_memstream(&buf, &len);
  for (const char *e; (e = strstr(s, old)); s = e + k) { fwrite(s, 1, (size_t)(e - s), out); fputs(new, out); }
  fputs(s, out);
  fclose(out);
  V *r = str(GC_STRDUP(buf));
  free(buf);
  return r;
}

PRIM(p_join) { /* (%str-join sep xs): the xs, printed as by str, with sep between */
  const char *sep = sarg(&a, "join");
  return str(join(seq(arg(&a, "join")), 0, sep));
}

PRIM(p_find) { /* (%str-find s sub [start]): the index of sub at or after start, or nil */
  const char *s = sarg(&a, "find"), *sub = sarg(&a, "find");
  long start = iscons(a) ? iarg(&a, "find") : 0, n = (long)strlen(s);
  if (start < 0 || start > n) return NIL;
  const char *e = strstr(s + start, sub);
  return e ? num(e - s) : NIL;
}
PRIM(p_affix) { /* (%str-affix s x which): 1 if s starts with x, 2 if it ends with x */
  const char *s = sarg(&a, "starts-with?"), *x = sarg(&a, "starts-with?");
  size_t n = strlen(s), k = strlen(x);
  if (iarg(&a, "starts-with?") == 1) return boolv(!strncmp(s, x, k));
  return boolv(k <= n && !strcmp(s + n - k, x));
}
PRIM(p_substring) { /* (%str-substring s start [end]); negative indices count from the end */
  const char *s = sarg(&a, "substring");
  long n = (long)strlen(s), lo = iarg(&a, "substring"), hi = iscons(a) ? iarg(&a, "substring") : n;
  if (lo < 0) lo += n;
  if (hi < 0) hi += n;
  if (lo < 0 || hi > n || lo > hi) die("substring: range %ld..%ld is outside 0..%ld", lo, hi, n);
  return substr(s + lo, (size_t)(hi - lo));
}
PRIM(p_chars) { /* each byte of s as a one-character string */
  V *head = NIL, **t = &head;
  for (const char *s = sarg(&a, "chars"); *s; s++) t = push(t, substr(s, 1));
  return head;
}
PRIM(p_to_number) { /* an int or float, or nil if s is not a number */
  const char *s = sarg(&a, "to-number");
  char *end;
  long i = strtol(s, &end, 10);
  if (*s && !*end) return num(i);
  double d = strtod(s, &end);
  return *s && !*end ? flt(d) : NIL;
}

/* (format [stream] control arg ...) with directives ~a (as by str), ~s
 * (readably), ~d (an integer), ~f or ~,Nf (a float, N decimals), ~% (newline)
 * and ~~ (a tilde). Returns the string, or writes it to stream and returns nil. */
PRIM(p_format) {
  V *dest = arg(&a, "format");
  V *ctl = dest->t == T_STREAM ? arg(&a, "format") : dest;
  if (ctl->t != T_STR) die("format: expected a control string, got %s", tname(ctl));
  char *buf;
  size_t len;
  FILE *out = open_memstream(&buf, &len);
  for (const char *p = ctl->str; *p; p++) {
    if (*p != '~') { fputc(*p, out); continue; }
    int decimals = -1;
    if (p[1] == ',') { decimals = (int)strtol(p + 2, (char **)&p, 10); p--; }
    switch (*++p) {
    case '%': fputc('\n', out); continue;
    case '~': fputc('~', out); continue;
    case 0: fclose(out); free(buf); die("format: control string ends with ~");
    }
    if (!iscons(a)) { fclose(out); free(buf); die("format: too few arguments for \"%s\"", ctl->str); }
    V *x = arg(&a, "format");
    switch (*p) {
    case 'a': print(x, out, 0); break;
    case 's': print(x, out, 1); break;
    case 'd':
      if (x->t != T_INT) { fclose(out); free(buf); die("format: ~d needs an integer, got %s", vstr(x)); }
      fprintf(out, "%ld", x->i);
      break;
    case 'f':
      if (!isnum(x)) { fclose(out); free(buf); die("format: ~f needs a number, got %s", vstr(x)); }
      fprintf(out, "%.*f", decimals < 0 ? 6 : decimals, x->t == T_FLT ? x->d : (double)x->i);
      break;
    default: fclose(out); free(buf); die("format: unknown directive ~%c", *p);
    }
  }
  fclose(out);
  if (iscons(a)) { free(buf); die("format: too many arguments for \"%s\"", ctl->str); }
  V *r = str(GC_STRDUP(buf));
  free(buf);
  if (dest->t != T_STREAM) return r;
  if (!dest->io.f) die("format: stream %s is closed", dest->io.name);
  fputs(r->str, dest->io.f);
  return NIL;
}

void init_prim_str(void) {
  defprim("format", p_format);
  defprim("%str-split", p_split); defprim("%str-strip", p_strip); defprim("%str-lower", p_lower);
  defprim("%str-upper", p_upper); defprim("%str-replace", p_replace); defprim("%str-join", p_join);
  defprim("%str-find", p_find); defprim("%str-affix", p_affix); defprim("%str-substring", p_substring);
  defprim("%str-chars", p_chars); defprim("%str-to-number", p_to_number);
}
