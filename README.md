# tau-lisp

A small, immutable-by-default Lisp-1 written in C11: a new implementation of
the eval/apply core from John McCarthy's original paper, "Recursive Functions
of Symbolic Expressions and Their Computation by Machine" (1960).

```lisp
(defun area (shape)
  (match shape
    ({:type :circle :r r} (* pi r r))
    ({:type :rect :w w :h h} (* w h))))

(print (map area [{:type :circle :r 1.0} {:type :rect :w 3 :h 4}]))
;; [3.141592653589793 12]
```

## Build and run

You need a C11 compiler, GNU Make, the Boehm GC (`libgc`) and GMP (`libgmp`).

```sh
make                  # build ./tau, build/libtau.a and build/libtau.so
make test             # unit suites, output / process checks, static & shared embedding API
make install          # tau, libtau.{a,so}, tau.h, tau.pc under ~/local (PREFIX=...)
make uninstall        # remove those installed files (use the same PREFIX/DESTDIR)
make bench            # interpreter microbenchmarks
./tau                 # REPL (use rlwrap ./tau for line editing)
./tau script.tl a b   # run script.tl with args = ("a" "b")
```

Set `PREFIX` to change the install prefix. `DESTDIR` can stage the installation
under a packaging root, for example `make install PREFIX=/usr DESTDIR=/tmp/pkg`.
Installation also includes the Info manual (`info tau-lisp`) and the `tau(1)`
man page (`man tau`). Building the Info manual requires GNU makeinfo.

A script stops at its first uncaught error. The REPL reports the error and
goes on to the next form.

## Embedding

The interpreter is also a C/C++ library (`libtau.a` and `libtau.so`). A host
program includes `tau.h` and links with `pkg-config --cflags --libs tau`
(that is `-ltau -lgc -lgmp -lm`):

```c
#include <tau.h>

tau_init();
tau_val *v = tau_eval_string("(foldl + 0 (range 10))");
if (v) printf("%g\n", tau_to_double(v));
else fprintf(stderr, "%s\n", tau_last_error());
```

Host functions are added with `tau_defprim` / `tau_defprim_ctx`, opaque host
objects with `tau_userdata`, and errors are raised with `tau_error` or
`tau_throw`. Values are collected by the Boehm GC, which does not scan
`malloc`'d memory: a value kept only there must be held with `tau_pin_val`.
The header documents the whole API, and `tests/embed_test.c` exercises it.

## A quick tour

Values never change. Every collection operation returns a new value, and
vectors `[...]`, sets `#{...}` and hash maps `{...}` are persistent
structures, so the new value shares most of its memory with the old one.

Patterns work everywhere a name is bound: in `let`, `loop`, function
parameters and `match`.

```lisp
(loop ((i 0) (acc []))
  (if (= i 5) acc (recur (inc i) (conj acc (* i i)))))    ; [0 1 4 9 16]
```

Every tail call runs in constant stack space, and `loop` / `recur` give
explicit loops.

A call with holes `_` is a partial application. The threading macro `->`
passes a value through the holes of each form in turn:

```lisp
(-> [1 2 3 4] (filter (< 1 _) _) (map (* 10 _) _))      ; [20 30 40]
```

Modules use Python-style imports:

```lisp
(import (sort group-by :from seq))
(group-by (mod _ 2) (sort [5 3 8 1]))                    ; {0 [8] 1 [1 3 5]}
```

An error can be any value. `try` catches it, with optional `catch` and
`finally` clauses:

```lisp
(try (error "bad input: " 42)
     (catch msg (str "caught " msg)))                    ; "caught bad input: 42"
```

## What's included

- **The language:** lexical scope, pattern matching, macros, quasiquote,
  integers of any size, floats, persistent collections, `try` with
  pattern-matched `catch`, and tail calls in constant space.
- **The core library:** everyday functions available without an import, partly
  in C and partly in tau-lisp ([`lib/core.tl`](lib/core.tl)).
- **Modules:** `seq`, `set`, `math` and `string` for data; `io`, `regex`,
  `random` and `time` for the system; and `test` for unit tests.

## JSON and CSV

```lisp
(import json csv)
(json/parse "{\"active\":true,\"items\":[1,null]}") ; => {"active" t "items" [1 :null]}
(json/encode [t nil :null])                         ; => "[true,false,null]"
(csv/parse "name,id\nAda,00123")                    ; => [["name" "id"] ["Ada" "00123"]]
(csv/parse-maps "name,id\nAda,00123")               ; => [{"name" "Ada" "id" "00123"}]
```

JSON objects use string-keyed maps and arrays use vectors. JSON booleans
are `t` and `nil`, and null is `:null`. Parsing accepts UTF-8 and Unicode
escapes. It rejects duplicate object keys and U+0000, which Tau strings
cannot represent. Numbers use Tau integers and finite double-precision floats.
Encoding accepts the same value types.

CSV fields remain strings. Quoting supports doubled quotes and embedded
newlines. Records can end with LF or CRLF. `csv/parse` returns a vector of
row vectors. `csv/parse-maps` uses the first row as headers, requires unique
headers and equal row widths, and returns a vector of string-keyed maps.

## Documentation

The full language, core library, module system, standard library, and
implementation reference is in the Texinfo manual
([`docs/tau-lisp.texi`](docs/tau-lisp.texi)), installed as `info tau-lisp`,
alongside the [`tau(1)`](docs/tau.1) man page (`man tau`). See also
[Examples](examples/README.md) for programs from a language tour to graph
algorithms, number theory and a theorem prover.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | the interpreter: reader, evaluator, printer, hash tries, primitives |
| `lib/` | the core library and the built-in modules, compiled into `./tau` |
| `docs/` | the Texinfo manual (`tau-lisp.texi`) and man page (`tau.1`) |
| `examples/` | example programs |
| `tests/`, `bench/` | the test suites and the benchmarks |
