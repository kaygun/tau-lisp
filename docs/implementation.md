# Implementation notes

How the interpreter is put together. Memory is managed by the Boehm GC.

## The core library

Part of the language is written in tau-lisp itself, in `lib/core.tl`: the
macros `defmacro`, `defun`, `defun-mem`, `cond`, `and`, `or`, `loop`, `when`, `unless`,
`->` and `import`, and the functions `not`, the type predicates,
`atom?`, `list`, `identity`, `memoize`, `inc`, `dec`, `abs`, `reverse`, `foldr`, `into`,
`vector`, `hash-set`, `hash-map`, `keys` and `vals`. Functions that do a lot of
work per call (`map`, `filter`, `foldl`, `range`, `apply`, `format`) stay in
C. `import` sits on small C primitives: `read-file`, `eval`, `symbol` and the
module search. `try` is a special form in `eval.c`, so that its handler can be
in tail position and `recur` in its body is reported as an error;
`with-open` and `with-process` use the `%unwind-protect` primitive.

The library never redefines a global to change it. State that has to persist
is kept in boxes (`%box`, `%unbox`, `%box-set!`), mutable cells built by C
primitives: `memoize` keeps its cache in one that only the memoized function
can reach, the module loader keeps its registry of loaded modules in one, and
the `test` module keeps its registered tests and their results in three.

The built-in modules are the other files in `lib/`. They are written in
tau-lisp too, and call C primitives for system operations.

The Makefile turns `lib/core.tl` into `build/core.inc`, and every other
`lib/*.tl` into an entry of `build/stdlib.inc`, as C string literals that
`main.c` includes. The core library is evaluated at startup and then rebased
as the module `core`; the other modules are loaded when imported. Adding a file
to `lib/` adds a built-in module.

## Data representation

- **Values** are tagged structs managed by the Boehm GC.
- **Integers** are a `long` while they fit and a GMP `mpz_t` (`T_BIG`)
  otherwise. Every arithmetic primitive tries the `long` case first, with
  overflow checks, and only then uses GMP. Results are canonical: `big()` turns
  any result that fits back into a `long`, so a `T_BIG` is never equal to a
  `T_INT` and `=` and hashing need no cross-kind cases. GMP allocates through
  the GC (`GC_MALLOC_ATOMIC`), so big integers are collected like other values.
- **Environments** are association lists of `(symbol . value)` pairs. A
  function value holds the environment it was created in; a call binds the
  parameters on top of it. Global definitions are stored on the symbols.
- **Vectors** are arrays whose buffer is shared between versions. Each value
  records its own length, and the buffer records how much of it is filled. If a
  value ends exactly where the filled part ends, adding an element writes into
  the spare space (no copy), and older versions are unaffected because they
  never look past their own length. Appending with `conj` therefore takes
  amortized constant time. Replacing an element copies the array.
- **Maps and sets** are persistent hash tries (`hamt.c`). Each node has 16
  slots, indexed by 4 bits of a 64-bit hash per level. An update copies only
  the nodes on the path to the key, at most 16 levels and about 4 for a million
  keys. Keys whose full 64-bit hashes collide share a list at the bottom level.
  Lookup, `assoc`, `dissoc`, `conj`, and `disj` are effectively constant time,
  and map/set equality is linear. Hashes agree with `=`, so any value can be a
  key, including vectors, lists, sets, and maps.
- **Constant literals** such as `[1 2]`, `{:a 1}`, or `#{:x :y}`, whose
  elements are all numbers, strings, keywords, `nil`, `t`, or other constant
  literals, are marked by the reader; evaluating one returns the literal itself
  instead of building a new collection. This is safe because values are
  immutable.
- **Small integers** (-128 to 1023) are preallocated and shared. Special forms
  are dispatched on an id stored in their symbol, and symbols are interned in a
  hash table.

## Source layout

| File | Contents |
|---|---|
| `tau.h` | value type and shared declarations |
| `value.c` | objects, symbols, errors, equality, vectors, `get`, primitive registration |
| `hamt.c` | hash tries for maps and sets, value hashing |
| `print.c` | printer |
| `read.c` | reader |
| `eval.c` | environments, patterns, quasiquote, special forms (including `try`), macro expansion, holes, `recur`, eval/apply |
| `prim_num.c` | numbers, and `%mod-mul` / `%mod-exp` for the `math` module |
| `prim_coll.c` | collections, `range`, `map`, `filter`, `foldl`, `compare`, sorting |
| `prim_misc.c` | equality, types, output, errors (`throw`, `%unwind-protect`), `apply`, boxes for `memoize` |
| `prim_io.c` | streams over files, devices and processes |
| `prim_str.c` | `format`, and string functions for the `string` module |
| `prim_system.c` | POSIX time, pseudo-random, and regular-expression primitives |
| `main.c` | REPL, file runner, `read-file`, `eval`, `symbol`, module search, loading the core library |
| `../lib/core.tl` | the core library, in tau-lisp |
| `../lib/io.tl` | the built-in `io` module |
| `../lib/string.tl` | the built-in `string` module |
| `../lib/seq.tl`, `../lib/test.tl` | the built-in `seq` and `test` modules |
| `../lib/set.tl`, `../lib/math.tl` | the built-in `set` and `math` modules |
| `../lib/random.tl`, `../lib/time.tl`, `../lib/regex.tl` | pseudo-random, time, and regular-expression modules |

## Benchmarks

`make bench` runs `bench/bench.tl`; each workload reports the median of three
monotonic-clock measurements and its result.
