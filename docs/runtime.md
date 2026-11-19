# Runtime and implementation reference

## Output, strings, errors, files

| Function | Description |
|---|---|
| `(print x ...)` | print readably (strings keep their quotes), then a newline |
| `(println x ...)` | print with strings raw, then a newline |
| `(str x ...)` | concatenate the printed forms into a string |
| `(format control x ...)` | build a string from directives (see [Strings](libraries.md#strings)); with a stream first, write it there |
| `(error x ...)` | raise an error whose value is the message, the `x`s printed as by `str` |
| `(throw v)` | raise an error whose value is `v` (any value) |
| `(read-file "file.tl")` | every form in a file, as a list |
| `(eval form)` | evaluate a form at top level |
| `(symbol "name")` | the symbol with that name |
| `args` | the command-line arguments after the script, as a list of strings (`nil` in the REPL) |

Values that have no literal syntax print in angle brackets: `#<fn name>` for
functions, built-in or not (`#<fn anonymous>` for an unnamed one; a module
function that is an alias of a primitive prints with the primitive's name,
e.g. `string/split` as `#<fn %str-split>`),
`#<macro name>`, `#<closure name {binding value ...}>`, which shows the
closure's visible bindings, as `closure->map` returns them, and
`#<stream name>` or `#<binary-stream name>`, followed by `closed` once closed.

## Errors

An error is a value: the message string of a built-in error or of `error`, or
whatever was given to `throw`. `try` catches it:

```lisp
(try (car 5) (catch e (str "caught: " e)))        ; "caught: car: int is not a list"
(try (throw {:code 42}) (catch {:code c} c))      ; 42: the catch variable is a pattern
(try (risky) (catch e (log e) :fallback) (finally (cleanup)))
```

`(try body... (catch e handler...) (finally cleanup...))` evaluates `body`. If
it raises an error, the error is bound to `e` (which may be any pattern) and
the handler's value is returned. `finally` runs last in every case, including
when the handler itself raises an error. Both clauses are optional. A handler
can raise again, with `throw` or `error`, to pass the error outward.

An uncaught error aborts the current top-level form. The REPL then continues; a script
stops with exit status 1.

## Implementation notes

- **Values** are tagged structs managed by the Boehm GC.
- **Environments** are association lists of `(symbol . value)` pairs. A
  function value holds the environment it was created in; a call binds the
  parameters on top of it. The current closure is a separate list, consulted
  after the lexical environment, and global definitions are stored on the
  symbols themselves.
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
- `make bench` runs `bench/bench.tl`; each workload reports the median of three
  monotonic-clock measurements and its result.
- **Core library and built-in modules:** the Makefile turns `lib/core.tl` into
  `build/core.inc`, and every other `lib/*.tl` into an entry of
  `build/stdlib.inc`, as C string literals that `main.c` includes. The core
  library is evaluated at startup and then rebased as the module `core`; the
  others are loaded when imported. Adding a file to `lib/` adds a built-in
  module.
- **Source layout** (`src/`):

  | File | Contents |
  |---|---|
  | `tau.h` | value type and shared declarations |
  | `value.c` | objects, symbols, errors, equality, vectors, `get`, primitive registration |
  | `hamt.c` | hash tries for maps and sets, value hashing |
  | `print.c` | printer |
  | `read.c` | reader |
  | `eval.c` | environments, patterns, quasiquote, special forms, macro expansion, holes, `recur`, eval/apply |
  | `prim_num.c` | numbers |
  | `prim_coll.c` | collections, `range`, `map`, `filter`, `foldl`, `compare`, sorting |
  | `prim_misc.c` | equality, types, output, errors (`%try`, `throw`, `%unwind-protect`), closures, `apply` |
  | `prim_io.c` | streams over files, devices and processes |
  | `prim_str.c` | `format`, and string functions for the `string` module |
  | `prim_system.c` | POSIX time, pseudo-random, and regular-expression primitives |
  | `main.c` | REPL, file runner, `read-file`, `eval`, `symbol`, module search, loading the core library |
  | `../lib/core.tl` | the core library, in tau-lisp |
  | `../lib/io.tl` | the built-in `io` module |
  | `../lib/string.tl` | the built-in `string` module |
  | `../lib/seq.tl`, `../lib/test.tl` | the built-in `seq` and `test` modules |
  | `../lib/random.tl`, `../lib/time.tl`, `../lib/regex.tl` | pseudo-random, time, and regular-expression modules |
