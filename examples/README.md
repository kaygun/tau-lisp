# Examples

Run from the repository root with `./tau examples/<file>.tl`. Programs are
standalone except for the `stats.tl` support module used by `modules.tl`.

| Example | Focus |
|---|---|
| [fizzbuzz.tl](fizzbuzz.tl) | `cond`, vector matching, and `loop` / `recur` |
| [symbolic.tl](symbolic.tl) | symbolic differentiation, quoted patterns, and quasiquote |
| [closures.tl](closures.tl) | named closures, lexical scope, and derived environments; ends with an intentional error |
| [sets.tl](sets.tl) | set operations, a sieve, and map frequency counts |
| [queens.tl](queens.tl) | recursive backtracking over vectors |
| [macros.tl](macros.tl) | holes, threading, and macros that generate code |
| [modules.tl](modules.tl) with [stats.tl](stats.tl) | imports, aliases, and module scoped macros |
| [io.tl](io.tl) | files, processes, text and byte streams; accepts an optional scratch path prefix |
| [strings.tl](strings.tl) | formatting, config parsing, and the string module |
| [libraries.tl](libraries.tl) | random values, timing, regular expressions, and sequence helpers |
