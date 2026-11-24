# Documentation

| Document | Read it for |
|---|---|
| [Language reference](language.md) | syntax, definitions, holes and `->`, special forms, patterns, scope, tail calls, errors, and pitfalls |
| [Core functions](core.md) | everything available without an import: numbers, equality and types, collections, higher-order functions, memoization, output and `format`, evaluation |
| [Modules](modules.md) | `import`, how modules are found, writing a module, and the `core` module |
| [Library reference](libraries.md) | `seq`, `set`, `math`, `string`, `io`, `regex`, `random`, `time` and `test` |
| [Implementation notes](implementation.md) | the core library, value representation, evaluation and errors, the source files, and the tests |
| [Examples](../examples/README.md) | example programs |
| [GNU Info manual](tau-lisp.texi) | installed user manual source (`info tau-lisp`) |
| [tau(1)](tau.1) | installed command-line manual source (`man tau`) |

New to tau-lisp? Read the tour in the [README](../README.md), then the
[language reference](language.md) up to [Special forms](language.md#special-forms),
and browse the [examples](../examples/README.md).

## Where to find a name

- A **special form** (`if`, `let`, `match`, `lambda`, `recur`, `def`, `try`,
  ...) or a **core macro** (`cond`, `loop`, `->`, `defun`, `import`, ...) is in
  the [language reference](language.md#special-forms).
- A **function you can use without an import** (`map`, `assoc`, `format`,
  `memoize`, ...) is in the [core functions](core.md).
- A **qualified name** such as `seq/sort` or `io/open` is in that module's
  section of the [library reference](libraries.md).
- A name that starts with **`%`** is internal; see
  [Names and pitfalls](language.md#names-and-pitfalls).
