/* format, and the string primitives behind the string module (lib/string.tl).
 * Strings are byte strings: lower and upper change ASCII letters only, and
 * indices count bytes. */
#include "tau_internal.h"

#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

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
      t = push(t, strn(s, (size_t)(e - s)));
      s = e;
    }
  }
  const char *sep = sarg(&a, "split");
  size_t k = strlen(sep);
  if (!k) die("split: empty separator");
  for (const char *e; (e = strstr(s, sep)); s = e + k) t = push(t, strn(s, (size_t)(e - s)));
  push(t, mkstr(s));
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
  return strn(s, (size_t)(e - s));
}

static V *map_chars(V *a, const char *who, int (*f)(int)) {
  const char *s = sarg(&a, who);
  V *r = strn(s, strlen(s));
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
  FILE *out = open_buffer(&buf, &len);
  for (const char *e; (e = strstr(s, old)); s = e + k) { fwrite(s, 1, (size_t)(e - s), out); fputs(new, out); }
  fputs(s, out);
  fclose(out);
  return take_str(buf);
}

PRIM(p_join) { /* (%str-join sep xs): the xs, printed as by str, with sep between */
  const char *sep = sarg(&a, "join");
  return join(arg(&a, "join"), 0, sep);
}

PRIM(p_find) { /* (%str-find s sub [start]): the index of sub at or after start, or nil */
  const char *s = sarg(&a, "find"), *sub = sarg(&a, "find");
  long start = iscons(a) ? iarg(&a, "find") : 0, n = (long)strlen(s);
  if (start < 0 || start > n) return NIL;
  const char *e = strstr(s + start, sub);
  return e ? num(e - s) : NIL;
}
static V *affix(V *a, int at_end, const char *who) { /* does s start (end) with x? */
  const char *s = sarg(&a, who), *x = sarg(&a, who);
  size_t n = strlen(s), k = strlen(x);
  return boolv(at_end ? k <= n && !strcmp(s + n - k, x) : !strncmp(s, x, k));
}
PRIM(p_starts_with) { return affix(a, 0, "starts-with?"); }
PRIM(p_ends_with) { return affix(a, 1, "ends-with?"); }
PRIM(p_substring) { /* (%str-substring s start [end]); negative indices count from the end */
  const char *s = sarg(&a, "substring");
  long n = (long)strlen(s), lo = iarg(&a, "substring"), hi = iscons(a) ? iarg(&a, "substring") : n;
  if (lo < 0) lo += n;
  if (hi < 0) hi += n;
  if (lo < 0 || hi > n || lo > hi) die("substring: range %ld..%ld is outside 0..%ld", lo, hi, n);
  return strn(s + lo, (size_t)(hi - lo));
}
PRIM(p_chars) { /* each byte of s as a one-character string */
  V *head = NIL, **t = &head;
  for (const char *s = sarg(&a, "chars"); *s; s++) t = push(t, strn(s, 1));
  return head;
}
PRIM(p_bytes) {
  const unsigned char *s = (const unsigned char *)sarg(&a, "bytes");
  size_t len = strlen((const char *)s);
  if (len > INT_MAX) die("bytes: string is too large for a vector");
  return vec_from_bytes(s, (int)len);
}

PRIM(p_from_bytes) {
  V *xs = arg(&a, "from-bytes");
  if (!iscons(xs) && xs != NIL && xs->t != T_VEC)
    die("from-bytes: expected a list or vector");
  CollIter iter = coll_iter(xs);
  if (xs->t == T_VEC) {
    long start = iscons(a) ? iarg(&a, "from-bytes") : 0;
    long end = iscons(a) ? iarg(&a, "from-bytes") : xs->vec.n;
    if (start < 0 || end < start || end > xs->vec.n)
      die("from-bytes: vector range %ld..%ld is outside 0..%d", start, end, xs->vec.n);
    iter.items += start;
    iter.remaining = (int)(end - start);
  } else if (iscons(a)) die("from-bytes: a range requires a vector");
  char *s = GC_MALLOC_ATOMIC((size_t)coll_iter_size(&iter) + 1);
  size_t i = 0;
  for (V *x; (x = coll_next(&iter));) {
    if (x->t != T_INT || x->i < 1 || x->i > 255)
      die("from-bytes: expected a byte in 1..255 (Tau strings cannot contain NUL)");
    s[i++] = (char)(unsigned char)x->i;
  }
  if (iter.list && iter.list != NIL) die("from-bytes: expected a proper list");
  s[i] = 0;
  return mkstr(s);
}

/* Scan codec input until a byte falls outside [low, high] or is a delimiter. */
PRIM(p_byte_span) {
  V *input = arg(&a, "%byte-span");
  long start = iarg(&a, "%byte-span");
  long low = iarg(&a, "%byte-span"), high = iarg(&a, "%byte-span");
  const char *delimiters = sarg(&a, "%byte-span");
  if (input->t != T_VEC || start < 0 || start > input->vec.n)
    die("%%byte-span: expected a vector and an index in range");
  int i = (int)start;
  for (; i < input->vec.n; i++) {
    V *byte = input->vec.e[i];
    if (byte->t != T_INT || byte->i < low || byte->i > high ||
        strchr(delimiters, (unsigned char)byte->i)) break;
  }
  return num(i);
}

PRIM(p_to_number) { /* an int or float, or nil if s is not a number */
  V *v = parse_number(sarg(&a, "to-number"));
  return v ? v : NIL;
}

/* (format [stream] control arg ...) with directives ~a (as by str), ~s
 * (readably), ~d (an integer), ~f or ~,Nf (a float, N decimals), ~% (newline)
 * and ~~ (a tilde). Returns the string, or writes it to stream and returns nil. */
enum { MAX_DECIMALS = 1100 }; /* every double is exact with 1074 */
typedef struct { const char *control; V *args; } Format;
static void write_format(FILE *out, void *ctx) {
  const char *control = ((Format *)ctx)->control;
  V *a = ((Format *)ctx)->args;
  for (const char *p = control; *p; p++) {
    if (*p != '~') { fputc(*p, out); continue; }
    long decimals = 6;
    if (p[1] == ',') {
      decimals = strtol(p + 2, (char **)&p, 10);
      if (decimals < 0 || decimals > MAX_DECIMALS)
        die("format: the number of decimals must be from 0 to %d", MAX_DECIMALS);
      p--;
    }
    switch (*++p) {
    case '%': fputc('\n', out); continue;
    case '~': fputc('~', out); continue;
    case 0: die("format: control string ends with ~");
    }
    if (!iscons(a)) die("format: too few arguments for \"%s\"", control);
    V *x = arg(&a, "format");
    switch (*p) {
    case 'a': print(x, out, 0); break;
    case 's': print(x, out, 1); break;
    case 'd':
      if (!isint(x)) die("format: ~d needs an integer, got %s", vstr(x));
      print(x, out, 0);
      break;
    case 'f':
      if (!isnum(x)) die("format: ~f needs a number, got %s", vstr(x));
      fprintf(out, "%.*f", (int)decimals, num_dbl(x));
      break;
    default: die("format: unknown directive ~%c", *p);
    }
  }
  if (iscons(a)) die("format: too many arguments for \"%s\"", control);
}
PRIM(p_format) {
  V *dest = arg(&a, "format");
  V *ctl = dest->t == T_STREAM ? arg(&a, "format") : dest;
  if (ctl->t != T_STR) die("format: expected a control string, got %s", tname(ctl));
  Format format = {ctl->str, a};
  V *r = render(write_format, &format);
  if (dest->t != T_STREAM) return r;
  write_text(dest, r->str, "format");
  return NIL;
}

void init_prim_str(void) {
  defprim("format", p_format);
  defprim("%str-split", p_split); defprim("%str-strip", p_strip); defprim("%str-lower", p_lower);
  defprim("%str-upper", p_upper); defprim("%str-replace", p_replace); defprim("%str-join", p_join);
  defprim("%str-find", p_find); defprim("%str-starts-with?", p_starts_with);
  defprim("%str-ends-with?", p_ends_with); defprim("%str-substring", p_substring);
  defprim("%str-bytes", p_bytes); defprim("%str-from-bytes", p_from_bytes);
  defprim("%byte-span", p_byte_span);
  defprim("%str-chars", p_chars); defprim("%str-to-number", p_to_number);
}
