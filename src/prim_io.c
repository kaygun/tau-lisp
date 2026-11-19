/* Streams: files, devices, and pipes to child processes. The io module
 * (lib/io.tl) builds with-open, with-process, and friends on these %io-
 * primitives.
 *
 * A stream is text (read-line, read-all, write a string) or binary (read and
 * write vectors of byte values 0-255). For a process, stderr can be merged
 * into the output stream, collected separately in a temporary file (read with
 * %io-errors), or left on the terminal. */
#include "tau.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static V *stream(FILE *f, const char *name, int pid, FILE *err, int binary) {
  V *s = mk(T_STREAM);
  s->io.f = f;
  s->io.err = err;
  s->io.name = name;
  s->io.pid = pid;
  s->io.status = -1;
  s->io.binary = (short)binary;
  return s;
}

static int close_stream(V *s) { /* a process's exit status, 0 for a file */
  if (!s->io.f) return s->io.status;
  fclose(s->io.f);
  s->io.f = NULL;
  int status = 0;
  if (s->io.pid > 0 && waitpid(s->io.pid, &status, 0) > 0)
    status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  return s->io.status = (short)status;
}
/* streams that are garbage collected without being closed get closed then */
static void finalize(void *obj, void *data) {
  (void)data;
  V *s = obj;
  close_stream(s);
  if (s->io.err) fclose(s->io.err);
}
static V *owned(V *s) { GC_register_finalizer(s, finalize, NULL, NULL, NULL); return s; }

static V *sarg(V **a, const char *who, int binary) { /* an open stream of the right kind */
  V *s = arg(a, who);
  if (s->t != T_STREAM) die("%s: expected a stream, got %s", who, tname(s));
  if (!s->io.f) die("%s: stream %s is closed", who, s->io.name);
  if (binary >= 0 && s->io.binary != binary)
    die("%s: %s is a %s stream; use %s", who, s->io.name, s->io.binary ? "binary" : "text",
        s->io.binary ? "read and write-bytes" : "read-line, read-lines, read-all and write");
  return s;
}

/* options: a mode keyword, :binary or :text, and :stderr followed by
 * :merge, :separate or :inherit */
typedef struct { V *mode; int binary; V *err; } Opts;
static Opts options(V *a, const char *who, V *dflt) {
  Opts o = {dflt, 0, NULL};
  for (; iscons(a); a = cdr(a)) {
    V *k = car(a);
    if (k == intern(":binary") || k == intern(":text")) o.binary = k == intern(":binary");
    else if (k == intern(":stderr") && iscons(cdr(a))) o.err = car(a = cdr(a));
    else if (iskw(k)) o.mode = k;
    else die("%s: unexpected option %s", who, vstr(k));
  }
  return o;
}

/* (%io-open path option ...) with mode :read (default) :write :append :update */
PRIM(p_open) {
  V *p = arg(&a, "open");
  if (p->t != T_STR) die("open: expected a path string, got %s", tname(p));
  Opts o = options(a, "open", intern(":read"));
  static const char *modes[][2] = {{":read", "r"}, {":write", "w"}, {":append", "a"}, {":update", "r+"}};
  const char *mode = NULL;
  for (int i = 0; i < 4; i++) if (o.mode == intern(modes[i][0])) mode = modes[i][1];
  if (!mode) die("open: mode must be :read, :write, :append or :update, got %s", vstr(o.mode));
  FILE *f = fopen(p->str, mode);
  if (!f) die("open: %s: %s", p->str, strerror(errno));
  return owned(stream(f, p->str, 0, NULL, o.binary));
}

/* (%io-spawn cmd option ...): cmd is a string run by sh -c, or a vector or
 * list of strings run directly. :read (default) reads the child's stdout,
 * :write feeds its stdin. :stderr defaults to :merge for :read and :separate
 * for :write. */
PRIM(p_spawn) {
  V *cmd = arg(&a, "spawn");
  Opts o = options(a, "spawn", intern(":read"));
  int writing = o.mode == intern(":write");
  if (!writing && o.mode != intern(":read")) die("spawn: mode must be :read or :write, got %s", vstr(o.mode));
  V *how = o.err ? o.err : intern(writing ? ":separate" : ":merge");
  if (how == intern(":merge") && writing) die("spawn: :stderr :merge needs :read; use :separate");
  if (how != intern(":merge") && how != intern(":separate") && how != intern(":inherit"))
    die("spawn: :stderr must be :merge, :separate or :inherit, got %s", vstr(how));

  const char **argv;
  if (cmd->t == T_STR) {
    static const char *sh[4] = {"/bin/sh", "-c", NULL, NULL};
    sh[2] = cmd->str;
    argv = sh;
  } else {
    V *l = seq(cmd);
    int n = 0;
    for (V *x = l; iscons(x); x = cdr(x)) n++;
    if (!n) die("spawn: empty command");
    argv = GC_MALLOC(sizeof(char *) * (size_t)(n + 1));
    for (int i = 0; iscons(l); l = cdr(l), i++) {
      if (car(l)->t != T_STR) die("spawn: command words must be strings");
      argv[i] = car(l)->str;
    }
  }
  FILE *err = how == intern(":separate") ? tmpfile() : NULL;
  int fd[2];
  if (pipe(fd) < 0) die("spawn: %s", strerror(errno));
  int mine = writing ? fd[1] : fd[0], theirs = writing ? fd[0] : fd[1];
  fcntl(mine, F_SETFD, FD_CLOEXEC); /* later children must not inherit our end */
  fflush(NULL);
  pid_t pid = fork();
  if (pid < 0) die("spawn: %s", strerror(errno));
  if (pid == 0) {
    dup2(theirs, writing ? 0 : 1);
    if (how == intern(":merge")) dup2(theirs, 2);
    if (err) dup2(fileno(err), 2);
    close(theirs);
    execvp(argv[0], (char **)argv);
    fprintf(stderr, "%s: %s\n", argv[0], strerror(errno));
    _exit(127); /* exec failed: the usual "command not found" status */
  }
  close(theirs);
  return owned(stream(fdopen(mine, writing ? "w" : "r"), join(cons(cmd, NIL), 0, ""), pid, err, o.binary));
}

PRIM(p_close) { /* closing again just returns the status again */
  V *s = arg(&a, "close");
  if (s->t != T_STREAM) die("close: expected a stream, got %s", tname(s));
  return num(close_stream(s));
}

/* everything from f's current position to its end, as a fresh buffer */
static char *slurp(FILE *f, size_t *len) {
  char *buf, chunk[4096];
  FILE *out = open_memstream(&buf, len);
  for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) fwrite(chunk, 1, n, out);
  fclose(out);
  return buf;
}
static V *gc_string(char *buf) { V *s = str(GC_STRDUP(buf)); free(buf); return s; }

PRIM(p_read_line) { /* the next line without its newline, or nil at the end */
  V *s = sarg(&a, "read-line", 0);
  char *line = NULL;
  size_t cap = 0;
  ssize_t n = getline(&line, &cap, s->io.f);
  if (n < 0) { free(line); return NIL; }
  if (n > 0 && line[n - 1] == '\n') line[--n] = 0;
  return gc_string(line);
}
PRIM(p_read_all) { /* the rest of a text stream as one string */
  size_t len;
  return gc_string(slurp(sarg(&a, "read-all", 0)->io.f, &len));
}
PRIM(p_read) { /* (%io-read s [n]): up to n bytes (default: all) as a vector, or nil at the end */
  V *s = sarg(&a, "read", 1);
  long want = iscons(a) ? iarg(&a, "read") : -1;
  unsigned char *buf;
  size_t len;
  if (want < 0) buf = (unsigned char *)slurp(s->io.f, &len);
  else {
    buf = malloc((size_t)want + 1);
    len = fread(buf, 1, (size_t)want, s->io.f);
  }
  V *v = NIL;
  if (len > 0 || want == 0) {
    v = coll(T_VEC, (int)len);
    for (size_t i = 0; i < len; i++) v->vec.e[i] = num(buf[i]);
  }
  free(buf);
  return v;
}
PRIM(p_write) { /* (%io-write s string) on a text stream */
  V *s = sarg(&a, "write", 0), *x = arg(&a, "write");
  if (x->t != T_STR) die("write: expected a string, got %s", tname(x));
  if (fputs(x->str, s->io.f) < 0) die("write: %s: %s", s->io.name, strerror(errno));
  return NIL;
}
PRIM(p_write_bytes) { /* (%io-write-bytes s bytes) on a binary stream */
  V *s = sarg(&a, "write-bytes", 1), *v = arg(&a, "write-bytes");
  for (V *l = seq(v); iscons(l); l = cdr(l)) {
    V *b = car(l);
    if (b->t != T_INT || b->i < 0 || b->i > 255) die("write-bytes: %s is not a byte (0-255)", vstr(b));
    if (fputc((int)b->i, s->io.f) == EOF) die("write-bytes: %s: %s", s->io.name, strerror(errno));
  }
  return NIL;
}
PRIM(p_flush) { fflush(sarg(&a, "flush", -1)->io.f); return NIL; }
PRIM(p_errors) { /* what a process wrote to stderr with :stderr :separate, so far */
  V *s = arg(&a, "errors");
  if (s->t != T_STREAM) die("errors: expected a stream, got %s", tname(s));
  if (!s->io.err) return str("");
  /* the child shares this file's offset, so read with pread and leave it be */
  int fd = fileno(s->io.err);
  off_t len = lseek(fd, 0, SEEK_END);
  char *buf = GC_MALLOC_ATOMIC((size_t)len + 1);
  ssize_t n = len > 0 ? pread(fd, buf, (size_t)len, 0) : 0;
  buf[n > 0 ? n : 0] = 0;
  return str(buf);
}
PRIM(p_binary) {
  V *s = arg(&a, "binary?");
  return boolv(s->t == T_STREAM && s->io.binary);
}

void init_prim_io(void) {
  defprim("%io-open", p_open); defprim("%io-spawn", p_spawn); defprim("%io-close", p_close);
  defprim("%io-read-line", p_read_line); defprim("%io-read-all", p_read_all);
  defprim("%io-read", p_read); defprim("%io-write", p_write);
  defprim("%io-write-bytes", p_write_bytes); defprim("%io-flush", p_flush);
  defprim("%io-errors", p_errors); defprim("%io-binary?", p_binary);
  intern("%io-stdin")->sym.gval = stream(stdin, "stdin", 0, NULL, 0);
  intern("%io-stdout")->sym.gval = stream(stdout, "stdout", 0, NULL, 0);
  intern("%io-stderr")->sym.gval = stream(stderr, "stderr", 0, NULL, 0);
}
