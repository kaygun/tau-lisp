# Documentation

| Document | Read it for |
|---|---|
| [Language reference](language.md) | syntax, special forms, patterns, holes and `->`, scope, tail calls, errors, and modules |
| [Core functions](core.md) | everything available without an import: numbers, equality and types, collections, higher-order functions, output and `format`, evaluation |
| [Library reference](libraries.md) | the built-in modules `string`, `seq`, `set`, `math`, `io`, `regex`, `random`, `time` and `test` |
| [Implementation notes](implementation.md) | how the interpreter is built: the core library, value representation, persistent vectors and hash tries, the source files |
| [Examples](../examples/README.md) | example programs, from a language tour to graph algorithms and a theorem prover |

## Where to find a name

- A **special form** (`if`, `let`, `match`, `lambda`, `recur`, `def`, ...) or a
  **core macro** (`cond`, `loop`, `try`, `->`, `import`, ...) is in the
  [language reference](language.md#special-forms).
- A **function you can use without an import** is in the
  [core functions](core.md).
- A **function from a module** (written `seq/sort`, `io/open`, ...) is in that
  module's section of the [library reference](libraries.md).
- A name that starts with `%` is internal. See
  [Reserved names](language.md#reserved-names).
