# Implementation notes

How the interpreter is put together: about 2,100 lines of C in `src/` and
400 of tau-lisp in `lib/`. Memory is managed by the Boehm GC, and big integers
use GMP.

- [The core library](#the-core-library)
- [Data representation](#data-representation)
- [Evaluation](#evaluation)
- [Source layout](#source-layout)
- [Tests and benchmarks](#tests-and-benchmarks)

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
`embed.c` includes. The core library is evaluated at startup and then rebased
as the module `core`; the other modules are loaded when imported. Adding a file
to `lib/` adds a built-in module.

## Data representation

- **Values** are tagged structs managed by the Boehm GC.
- **Integers** are a `long` while they fit and a GMP `mpz_t` (`T_BIG`)
  otherwise. Every arithmetic primitive tries the `long` case first, with
  overflow checks, and only then uses GMP. Results are canonical: `take_big()` turns
  any result that fits back into a `long`, so a `T_BIG` is never equal to a
  `T_INT` and `=` and hashing need no cross-kind cases. GMP allocates through
  the GC (`GC_MALLOC_ATOMIC`), so big integers are collected like other values.
- **Environments** are linked records containing a symbol and its value.
  Functions capture their lexical environment. Named functions add their
  self-binding when created, and each call adds parameter bindings. Global
  definitions are stored on the symbols.
- **Vectors** are arrays whose buffer is shared between versions. Each value
  records its own length, and the buffer records how much of it is filled. If a
  value ends exactly where the filled part ends, adding an element writes into
  the spare space (no copy), and older versions are unaffected because they
  never look past their own length. Appending with `conj` therefore takes
  amortized constant time. A call to `assoc` copies the array on its first
  replacement and applies subsequent replacements to private storage.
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

## Evaluation

- **`eval`** is a loop over a `switch`: every form in tail position (the
  branches of `if`, the last form of a body, a function call) jumps back to
  the top instead of recursing, which is what makes tail calls run in constant
  stack space. `recur` re-enters the current function the same way; a `recur`
  that reaches anything other than a tail position comes back as a `T_RECUR`
  value and is reported as an error.
- **Macros** displace their call: the expansion is written over the calling
  form, so a call site expands once. `eval` of a quoted form works on a copy
  (`eval_copy`), so data the program holds is never changed.
- **Errors** are raised with `longjmp` to the innermost handler, carrying the
  error value in `errval`. `protect` (in `error.c`) sets a handler and calls a
  function; `try` and `%unwind-protect` use it, and `tau_eval_stream` in
  `embed.c` catches errors per form so the host can report them and continue.
  Because the handler is a C frame, a `try` body cannot be in tail position,
  while its catch handler, which runs after the error is caught, can.

## Source layout

| File | Contents |
|---|---|
| `tau.h` | public C/C++ embedding API |
| `tau_internal.h` | internal value type and `tau__*`-namespaced declarations |
| `value.c` | objects, symbols, equality, primitive registration |
| `collection.c` | persistent vectors, generic collection operations, shared traversal |
| `error.c` | raised values, protected calls, and cleanup shared by `try` and `%unwind-protect` |
| `hamt.c` | hash tries for maps and sets, value hashing |
| `print.c` | printer |
| `read.c` | single-form reader and protected reads of whole sources |
| `env.c` | lexical bindings and structural patterns |
| `eval.c` | quasiquote, special forms, macro expansion, holes, `recur`, eval/apply |
| `prim_num.c` | numbers, with GMP fallbacks; `%mod-mul`, `%mod-exp` and `%isqrt` for the `math` module |
| `prim_coll.c` | collections, `range`, `map`, `filter`, `foldl` |
| `prim_order.c` | ordering across value types and stable sorting |
| `prim_misc.c` | equality, types, output, errors (`throw`, `%unwind-protect`), `apply`, boxes for `memoize` |
| `prim_io.c` | streams over files, devices and processes; their errors |
| `prim_str.c` | `format`, and string functions for the `string` module |
| `prim_system.c` | POSIX time, pseudo-random, and regular-expression primitives |
| `module.c` | built-in module sources, filesystem search, and primitives used by `import` |
| `embed.c` | startup, loading the core library, and the embedding API of `tau.h` |
| `main.c` | prompt and output policy for the public embedding API |

The CLI uses only the public embedding API. Startup registers the C primitives
before evaluating the generated `core.inc`. Tau's `import` implementation in
`lib/core.tl` handles naming and caching, and calls `module.c` to read built-in
sources from `stdlib.inc` or find files. The reader and evaluator share the
value and collection implementation. `value.c` and `hamt.c` depend on each
other because structural equality looks up trie entries and trie lookups
compare keys.

`seq`, the higher-order collection primitives, and sorting share traversal.
They read lists and vectors directly and traverse sets and maps in trie order.
Maps yield `[key value]` pairs. Only `seq` needs to turn the input into a list.

In `lib/`, `core.tl` is the core library and each other file is the built-in
module of the same name. The modules that wrap system facilities (`io`,
`string`, `regex`, `random`, `time`) are thin layers over `%`-named primitives;
`seq`, `set`, `math` and `test` are mostly tau-lisp.

## Tests and benchmarks

`make test` runs three kinds of test:

| File | What it checks |
|---|---|
| `tests/unit.tl` | the unit suites in `tests/unit/` (`core`, `collections`, `libraries`, `io`, `errors`), written with the [`test` module](libraries.md#the-test-module); values and exact error messages |
| `tests/test.tl` | printed output, module loading, I/O and uncaught errors, compared line by line with `tests/expected.txt` |
| `tests/embed_test.c` | the embedding API from a host linked against both `libtau.a` and `libtau.so`: evaluation, collections, errors, host primitives, userdata, output redirection, pinned values |

To add unit tests, add a `deftest` to the suite that fits, or create a new file
`tests/unit/name.tl` that imports `deftest` and `check` from `test`, and add
`unit.name` to the import in `tests/unit.tl`. Behaviour that can only be seen
in printed output goes in `tests/test.tl`, with its output added to
`tests/expected.txt`. `tests/mathx.tl` and `tests/geo/` are modules that the
tests import. Scratch files go in `build/`.

`make bench` runs `bench/bench.tl`; each workload reports the median of three
monotonic-clock measurements and its result.
