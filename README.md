# tau-lisp

A small, immutable-by-default Lisp-1 written in C11. It was inspired by
[sectorlisp](https://github.com/jart/sectorlisp)'s eval/apply core, and adds:

- pattern matching in `let`, `loop`, function parameters, and `match`
- literals for vectors `[...]`, sets `#{...}`, and hash maps `{...}`
- lexical scope plus **named closures**: names a function leaves free are
  supplied at the call site with `with-closure`
- tail-call elimination and Clojure-style `loop` / `recur`
- **holes** for partial application, `(map (+ 10 _) xs)`, and a hole-based
  threading macro `->`
- **modules** with Python-style imports: `(import (mean (stddev sd) :from stats))`
- `try` / `catch` / `finally`, with any value as an error
- `(format "x = ~a" x)` and a `string` module
- a `seq` module (`sort`, `group-by`, `take`, `zip`, ...) and a `test` module
- `random`, `time`, and `regex` modules for pseudo-random values, clocks and
  sleeping, and POSIX extended regular expressions
- an `io` module: `with-open` for files, pipes and devices (text or bytes), and
  `with-process` for reading a command's output, with its stderr, as a stream
- persistent hash-trie maps and sets, integers and floats
- a core library written in tau-lisp itself (`lib/core.tl`)

```lisp
(defun area (shape)
  (match shape
    ({:type :circle :r r} (* pi r r))
    ({:type :rect :w w :h h} (* w h))))

(print (map area [{:type :circle :r 1.0} {:type :rect :w 3 :h 4}]))
;; [3.141592653589793 12]
```

## Build and run

Requirements: a C11 compiler, GNU Make, and the Boehm GC (`libgc`).

```sh
make                  # build ./tau
make test             # unit suites and output / process checks
make bench            # interpreter microbenchmarks
./tau                 # REPL (use rlwrap ./tau for line editing)
./tau script.tl a b   # run script.tl with args = ("a" "b")
```

A script stops at its first uncaught error. The REPL reports an error and
continues with the next form.

## Examples

Browse the [example index](examples/README.md). Most files run independently
with `./tau examples/name.tl`; `stats.tl` supports `modules.tl`.

## Documentation

- [Language reference](docs/language.md)
- [Standard library reference](docs/libraries.md)
- [Runtime and implementation notes](docs/runtime.md)
