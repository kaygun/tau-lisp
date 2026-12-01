# tau-lisp

A small Lisp-1 with immutable values, written in C11. It is a new
implementation of the eval/apply core from John McCarthy's 1960 paper,
"Recursive Functions of Symbolic Expressions and Their Computation by
Machine", extended with pattern matching, persistent collections, integers of
any size, and modules. It can be used from a REPL, for scripts, or as a library
in C and C++ programs.

```lisp
(defun area (shape)
  (match shape
    ({:type :circle :r r} (* pi r r))
    ({:type :rect :w w :h h} (* w h))))

(map area [{:type :circle :r 1.0} {:type :rect :w 3 :h 4}])   ; => [3.141592653589793 12]
```

## Quick start

You need a C11 compiler, GNU Make, GNU objcopy (binutils), the Boehm GC
(`libgc`) and GMP (`libgmp`).

```sh
make                  # build ./tau and the libraries
./tau                 # start the REPL (rlwrap ./tau adds line editing)
./tau script.tl a b   # run a script with args = ("a" "b")
make test             # run the tests
make install          # install under ~/local, or PREFIX=...
```

`make install` also needs GNU makeinfo, to build the manual. The manual's
first chapter covers packaging, and setting up an editor with `tau --lsp`.

## A taste of the language

**Values never change.** An update returns a new collection, which shares
memory with the old one where it can.

**Patterns work wherever a name is bound:** in `let`, `loop`, `match` and
function parameters. Tail calls, including `recur`, use constant stack space.

```lisp
(loop ((i 0) (squares []))
  (if (= i 5) squares (recur (inc i) (conj squares (* i i)))))   ; => [0 1 4 9 16]
```

**Holes make functions.** A call with `_` waits for the missing arguments, and
`->` passes a value through the holes in each step.

```lisp
(-> [1 2 3 4] (filter (< 1 _) _) (map (* 10 _) _))   ; => [20 30 40]
```

**Imports say where names come from:**

```lisp
(import json (sort :from seq))
(sort [5 3 8 1])                            ; => [1 3 5 8]
(json/parse "{\"ok\":true,\"n\":[1,null]}")   ; => {"ok" t "n" [1 :null]}
```

**Any value can be an error,** and `catch` takes a pattern:

```lisp
(try (throw {:code 42}) (catch {:code c} c))   ; => 42
```

The built-in modules are `seq`, `set`, `math`, `string`, `json` and `csv` for
data; `io`, `regex`, `random` and `time` for the system; and `test` for unit
tests.

## Using it from C

```c
#include <stdio.h>
#include <tau.h>

int main(void) {
  tau_val *v = tau_init() ? tau_eval_string("(foldl + 0 (range 10))") : NULL;
  if (!v) {
    fprintf(stderr, "%s\n", tau_last_error());
    return 1;
  }
  puts(tau_to_text(v, true));   /* 45 */
  return 0;
}
```

After installing, compile with `cc host.c $(pkg-config --cflags --libs tau)`.
Values kept only in `malloc`'d memory must be pinned. The manual's "Embedding
in C" chapter covers this, errors, and adding your own functions.

## Documentation

| For | See |
|---|---|
| a tutorial, the language, every module, embedding, and how it works inside | the manual: `info tau-lisp` once installed, or its source, [`docs/tau-lisp.texi`](docs/tau-lisp.texi) |
| the `tau` command | `man tau`, or [`docs/tau.1`](docs/tau.1) |
| each C function | [`src/tau.h`](src/tau.h) |
| complete programs, from a language tour to a theorem prover | [`examples/`](examples/README.md) |

To read the manual without installing it, run `make build/tau-lisp.info` and
then `info -f build/tau-lisp.info`. After changing the manual or this file, run
`make test-docs`, which needs Python 3. It checks the examples and the manual's
name index.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | the interpreter and the C API |
| `lib/` | the core library and the built-in modules, compiled into `tau` |
| `docs/` | the manual and the man page |
| `examples/` | example programs |
| `tests/`, `bench/` | the tests and the benchmarks |
