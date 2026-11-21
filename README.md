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
make                  # build ./tau
make test             # unit suites and output / process checks
make bench            # interpreter microbenchmarks
./tau                 # REPL (use rlwrap ./tau for line editing)
./tau script.tl a b   # run script.tl with args = ("a" "b")
```

A script stops at its first uncaught error. The REPL reports the error and
goes on to the next form.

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

- **Language:** lexical scope, macros, quasiquote, integers of any size,
  floats, and structural equality. See the
  [language reference](docs/language.md).
- **Core library:** `cond`, `and`, `or`, `loop`, `try`, `->`, `import` and the
  everyday functions, written in tau-lisp itself in
  [`lib/core.tl`](lib/core.tl), plus C primitives such as `map`, `format` and
  `print`. Everything available without an import is listed in the
  [core functions](docs/core.md).
- **Modules:** these ship with the interpreter and load with `import`. See the
  [library reference](docs/libraries.md).

  | Module | Contents |
  |---|---|
  | `seq` | `sort`, `group-by`, `take`, `zip`, `distinct`, and other sequence functions |
  | `set` | `union`, `intersection`, `difference`, `power-set`, `subsets`, `product` |
  | `math` | `gcd`, `mod-exp`, `crt`, `binomial`, `prime?`, `prime-factors`, ... |
  | `string` | `split`, `strip`, `replace`, `join`, `substring`, ... |
  | `io` | files, devices and pipes as text or byte streams; `with-open`, `with-process` |
  | `regex` | POSIX extended regular expressions |
  | `random` | pseudo-random numbers, `choice`, `shuffle` |
  | `time` | wall-clock and monotonic time, `sleep` |
  | `test` | `deftest`, `check`, `run-tests` |

## Examples

The [example index](examples/README.md) groups the programs as follows:

- a language tour: matching, macros, modules and backtracking
- the libraries and I/O
- graph algorithms: connected components, simple paths, maximal cliques,
  spanning forests, maximum flow, minimum cut and planarity
- number theory and combinatorics: the Möbius function, points on elliptic
  curves, graph counting with Burnside's lemma, necklaces and bracelets by
  Pólya counting, partition numbers, chromatic polynomials, primality tests,
  Latin squares and De Bruijn sequences
- a natural-deduction prover

Run any of them with `./tau examples/name.tl`.

## Documentation

The [documentation index](docs/README.md) lists the references and explains
where to look up a name.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | the interpreter: reader, evaluator, printer, hash tries, primitives |
| `lib/` | the core library and the built-in modules, compiled into `./tau` |
| `docs/` | the language, core-function and library references, and implementation notes |
| `examples/` | example programs |
| `tests/`, `bench/` | the test suites and the benchmarks |

How the interpreter represents values, environments, vectors and hash tries is
described in the [implementation notes](docs/implementation.md).
