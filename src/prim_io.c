/* Streams: files, devices, and pipes to child processes. The io module
 * (lib/io.tl) builds with-open, with-process, and friends on these %io-
 * primitives.
 *
 * A stream is text (read-line, read-all, write a string) or binary (read and
 * write vectors of byte values 0-255). For a process, stderr can be merged
 * into the output stream, collected separately in a temporary file (read with
 * %io-errors), or left on the terminal. */
#include "tau_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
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

static int wait_child(pid_t pid, int *status) {
  pid_t r;
  do r = waitpid(pid, status, 0); while (r < 0 && errno == EINTR);
  return r > 0;
}

/* A process's exit status, 0 for a file. *err is set to the errno of a
 * failed fclose (a final write that did not succeed), or 0. */
static int close_stream(V *s, int *err) {
  *err = 0;
  if (!s->io.f) return s->io.status;
  if (fclose(s->io.f) != 0) *err = errno;
  s->io.f = NULL;
  int status = 0;
  if (s->io.pid > 0 && wait_child(s->io.pid, &status))
    status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  return s->io.status = (short)status;
}
/* streams that are garbage collected without being closed get closed then */
static void finalize(void *obj, void *data) {
  (void)data;
  V *s = obj;
  int err;
  close_stream(s, &err); /* nobody to report an error to */
  if (s->io.err) fclose(s->io.err);
}
static V *owned(V *s) { GC_register_finalizer(s, finalize, NULL, NULL, NULL); return s; }

/* a stream argument. kind: 0 an open text stream, 1 an open binary stream,
 * -1 any open stream, -2 any stream, even a closed one */
enum { ANY_OPEN = -1, ANY = -2 };
static V *stream_arg(V **a, const char *who, int kind) {
  V *s = arg(a, who);
  if (s->t != T_STREAM) die("%s: expected a stream, got %s", who, tname(s));
  if (kind != ANY) check_stream(s, who, kind);
  return s;
}

/* option keywords, interned once by init_prim_io */
static V *K_read, *K_write, *K_binary, *K_text, *K_stderr, *K_merge, *K_separate, *K_inherit;

/* options: a mode keyword, :binary or :text, and :stderr followed by
 * :merge, :separate or :inherit */
typedef struct { V *mode; int binary; V *err; } Opts;
static Opts options(V *a, const char *who, V *dflt) {
  Opts o = {dflt, 0, NULL};
  for (; iscons(a); a = cdr(a)) {
    V *k = car(a);
    if (k == K_binary || k == K_text) o.binary = k == K_binary;
    else if (k == K_stderr && iscons(cdr(a))) o.err = car(a = cdr(a));
    else if (iskw(k)) o.mode = k;
    else die("%s: unexpected option %s", who, vstr(k));
  }
  return o;
}

/* (%io-open path option ...) with mode :read (default) :write :append :update */
PRIM(p_open) {
  const char *path = sarg(&a, "open");
  Opts o = options(a, "open", K_read);
  static const char *modes[][2] = {{":read", "r"}, {":write", "w"}, {":append", "a"}, {":update", "r+"}};
  const char *mode = NULL;
  for (int i = 0; i < 4; i++) if (o.mode == intern(modes[i][0])) mode = modes[i][1];
  if (!mode) die("open: mode must be :read, :write, :append or :update, got %s", vstr(o.mode));
  FILE *f = fopen(path, mode);
  if (!f) die("open: %s: %s", path, strerror(errno));
  return owned(stream(f, path, 0, NULL, o.binary));
}

/* Release what spawn has set up so far (a descriptor of -1, or a pid of -1, is
 * not there yet), then raise the error in errno. Closing our end of the pipe
 * first lets a started child finish before it is waited for. */
static _Noreturn void spawn_failed(FILE *err, int fd1, int fd2, pid_t pid) {
  int e = errno;
  if (fd1 >= 0) close(fd1);
  if (fd2 >= 0) close(fd2);
  if (pid > 0) wait_child(pid, NULL);
  if (err) fclose(err);
  die("spawn: %s", strerror(e));
}

/* (%io-spawn cmd option ...): cmd is a string run by sh -c, or a vector or
 * list of strings run directly. :read (default) reads the child's stdout,
 * :write feeds its stdin. :stderr defaults to :merge for :read and :separate
 * for :write. */
PRIM(p_spawn) {
  V *cmd = arg(&a, "spawn");
  Opts o = options(a, "spawn", K_read);
  int writing = o.mode == K_write;
  if (!writing && o.mode != K_read) die("spawn: mode must be :read or :write, got %s", vstr(o.mode));
  V *how = o.err ? o.err : writing ? K_separate : K_merge;
  if (how == K_merge && writing) die("spawn: :stderr :merge needs :read; use :separate");
  if (how != K_merge && how != K_separate && how != K_inherit)
    die("spawn: :stderr must be :merge, :separate or :inherit, got %s", vstr(how));

  const char **argv;
  if (cmd->t == T_STR) {
    static const char *sh[4] = {"/bin/sh", "-c", NULL, NULL};
    sh[2] = cmd->str;
    argv = sh;
  } else {
    CollIter words = coll_iter(cmd);
    size_t n = (size_t)coll_iter_size(&words);
    if (!n) die("spawn: empty command");
    argv = GC_MALLOC(sizeof(*argv) * (n + 1));
    for (size_t i = 0; i < n; i++) {
      V *word = coll_next(&words);
      if (word->t != T_STR) die("spawn: command words must be strings");
      argv[i] = word->str;
    }
  }
  FILE *err = NULL;
  if (how == K_separate && !(err = tmpfile()))
    die("spawn: cannot create a file for stderr: %s", strerror(errno));
  int fd[2];
  if (pipe(fd) < 0) spawn_failed(err, -1, -1, -1);
  int mine = writing ? fd[1] : fd[0], theirs = writing ? fd[0] : fd[1];
  fcntl(mine, F_SETFD, FD_CLOEXEC); /* later children must not inherit our end */
  fflush(NULL);
  pid_t pid = fork();
  if (pid < 0) spawn_failed(err, mine, theirs, -1);
  if (pid == 0) {
    dup2(theirs, writing ? 0 : 1);
    if (how == K_merge) dup2(theirs, 2);
    if (err) dup2(fileno(err), 2);
    close(theirs);
    signal(SIGPIPE, SIG_DFL); /* the interpreter ignores it; the command should not */
    execvp(argv[0], (char **)argv);
    fprintf(stderr, "%s: %s\n", argv[0], strerror(errno));
    _exit(127); /* exec failed: the usual "command not found" status */
  }
  close(theirs);
  FILE *f = fdopen(mine, writing ? "w" : "r");
  if (!f) spawn_failed(err, mine, -1, pid);
  return owned(stream(f, text(cmd, 0), pid, err, o.binary));
}

static V *stdout_stream;

PRIM(p_close) { /* closing again returns the same status */
  V *s = stream_arg(&a, "close", ANY);
  if (s == stdout_stream || (s->io.f && (s->io.f == stdin || s->io.f == stdout || s->io.f == stderr)))
    die("close: %s is a standard stream and cannot be closed", s->io.name);
  int err, status = close_stream(s, &err);
  /* A file whose buffered data could not be written is an error. A process
   * that stopped reading its input (EPIPE) reports through its exit status. */
  if (err && !(s->io.pid > 0 && err == EPIPE)) die("close: %s: %s", s->io.name, strerror(err));
  return num(status);
}

/* A failed read is an error, not the end of the stream. */
static void check_read(V *s, const char *who, int err) {
  if (!ferror(s->io.f)) return;
  clearerr(s->io.f);
  die("%s: %s: %s", who, s->io.name, strerror(err));
}

/* up to limit bytes from stream s (all of the rest if limit is negative), as a fresh
 * malloc'd buffer; the buffer grows with what is read, not with limit */
static char *slurp(V *s, const char *who, long limit, size_t *len) {
  char *buf, chunk[4096];
  FILE *out = open_buffer(&buf, len);
  for (size_t total = 0, n;; total += n) {
    size_t want = sizeof chunk;
    if (limit >= 0 && (size_t)limit - total < want) want = (size_t)limit - total;
    if (want == 0 || (n = fread(chunk, 1, want, s->io.f)) == 0) break;
    fwrite(chunk, 1, n, out);
  }
  int err = errno;
  fclose(out);
  if (ferror(s->io.f)) {
    free(buf);
    check_read(s, who, err);
  }
  return buf;
}

PRIM(p_read_line) { /* the next line without its newline, or nil at the end */
  V *s = stream_arg(&a, "read-line", 0);
  char *line = NULL;
  size_t cap = 0;
  ssize_t n = getline(&line, &cap, s->io.f);
  if (n < 0) {
    int err = errno;
    free(line);
    check_read(s, "read-line", err);
    return NIL;
  }
  if (n > 0 && line[n - 1] == '\n') line[--n] = 0;
  return take_str(line);
}
PRIM(p_read_all) { /* the rest of a text stream as one string */
  size_t len;
  return take_str(slurp(stream_arg(&a, "read-all", 0), "read-all", -1, &len));
}
PRIM(p_read_text) { /* exactly n bytes from a text stream */
  V *s = stream_arg(&a, "read-text", 0);
  long want = iarg(&a, "read-text");
  if (want < 0) die("read-text: byte count must be non-negative");
  size_t len;
  char *buf = slurp(s, "read-text", want, &len);
  if (len != (size_t)want || memchr(buf, 0, len)) {
    free(buf);
    die("read-text: short read or embedded NUL from %s", s->io.name);
  }
  return take_str(buf);
}
PRIM(p_read) { /* (%io-read s [n]): up to n bytes (default: all) as a vector, or nil at the end */
  V *s = stream_arg(&a, "read", 1);
  long want = -1; /* all of it */
  if (iscons(a) && (want = iarg(&a, "read")) < 0) die("read: byte count must be non-negative, got %ld", want);
  if (want > INT_MAX) die("read: %ld bytes are more than a vector can hold", want);
  size_t len;
  unsigned char *buf = (unsigned char *)slurp(s, "read", want, &len);
  if (len > INT_MAX) { free(buf); die("read: the stream holds more bytes than a vector can"); }
  V *v = len || want == 0 ? vec_from_bytes(buf, (int)len) : NIL;
  free(buf);
  return v;
}
PRIM(p_write) { /* (%io-write s string) on a text stream */
  V *s = stream_arg(&a, "write", 0);
  write_text(s, sarg(&a, "write"), "write");
  return NIL;
}
PRIM(p_write_bytes) { /* (%io-write-bytes s bytes) on a binary stream */
  V *s = stream_arg(&a, "write-bytes", 1), *v = arg(&a, "write-bytes");
  CollIter input = coll_iter(v);
  for (V *b; (b = coll_next(&input));) {
    if (b->t != T_INT || b->i < 0 || b->i > 255) die("write-bytes: %s is not a byte (0-255)", vstr(b));
    if (fputc((int)b->i, s->io.f) == EOF) die("write-bytes: %s: %s", s->io.name, strerror(errno));
  }
  return NIL;
}
PRIM(p_flush) {
  V *s = stream_arg(&a, "flush", ANY_OPEN);
  if (fflush(s->io.f) != 0) die("flush: %s: %s", s->io.name, strerror(errno));
  return NIL;
}
PRIM(p_errors) { /* what a process wrote to stderr with :stderr :separate, so far */
  V *s = stream_arg(&a, "errors", ANY);
  if (!s->io.err) return mkstr("");
  /* the child shares this file's offset, so read with pread and leave it be */
  int fd = fileno(s->io.err);
  off_t len = lseek(fd, 0, SEEK_END);
  if (len <= 0) return mkstr("");
  char *buf = GC_MALLOC_ATOMIC((size_t)len + 1);
  ssize_t n = pread(fd, buf, (size_t)len, 0);
  buf[n > 0 ? n : 0] = 0;
  return mkstr(buf);
}
PRIM(p_binary) {
  V *s = arg(&a, "binary?");
  return boolv(s->t == T_STREAM && s->io.binary);
}

void io_set_stdout(FILE *f) {
  if (stdout_stream) stdout_stream->io.f = f ? f : stdout;
}

void init_prim_io(void) {
  K_read = intern(":read"); K_write = intern(":write"); K_binary = intern(":binary");
  K_text = intern(":text"); K_stderr = intern(":stderr"); K_merge = intern(":merge");
  K_separate = intern(":separate"); K_inherit = intern(":inherit");
  defprim("%io-open", p_open); defprim("%io-spawn", p_spawn); defprim("%io-close", p_close);
  defprim("%io-read-line", p_read_line); defprim("%io-read-all", p_read_all);
  defprim("%io-read-text", p_read_text);
  defprim("%io-read", p_read); defprim("%io-write", p_write);
  defprim("%io-write-bytes", p_write_bytes); defprim("%io-flush", p_flush);
  defprim("%io-errors", p_errors); defprim("%io-binary?", p_binary);
  intern("%io-stdin")->sym.gval = stream(stdin, "stdin", 0, NULL, 0);
  stdout_stream = stream(current_out(), "stdout", 0, NULL, 0);
  intern("%io-stdout")->sym.gval = stdout_stream;
  intern("%io-stderr")->sym.gval = stream(stderr, "stderr", 0, NULL, 0);
}
