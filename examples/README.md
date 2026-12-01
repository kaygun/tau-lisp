# Examples

Run an example from the repository root with `./tau examples/<file>.tl`. Each
program runs on its own, with two exceptions: `modules.tl` imports the support
module `stats.tl`, and `prover.tl` needs a problem file (see below). The
manual's Tutorial introduces the features they use.

If you are new to tau-lisp, read them in the order of the first section. The
later sections use the same features on larger problems.

## Language tour

| Example | Shows |
|---|---|
| [fizzbuzz.tl](fizzbuzz.tl) | `cond`, vector matching, and `loop` / `recur` |
| [symbolic.tl](symbolic.tl) | symbolic differentiation, quoted patterns, and quasiquote |
| [sets.tl](sets.tl) | a sieve, the `set` module, and frequency counts in a map |
| [queens.tl](queens.tl) | recursive backtracking over vectors |
| [macros.tl](macros.tl) | holes, threading, and macros that generate code |
| [modules.tl](modules.tl) with [stats.tl](stats.tl) | imports, aliases, and macros scoped to a module |

## Libraries and I/O

| Example | Shows |
|---|---|
| [strings.tl](strings.tl) | formatting, parsing a config file, and the `string` module |
| [libraries.tl](libraries.tl) | random values, timing, regular expressions, and the `seq` functions |
| [io.tl](io.tl) | files, processes, and text and byte streams. It takes an optional prefix for its scratch files: `./tau examples/io.tl /tmp/my-run` |

## Graph algorithms

These examples store graphs as immutable sets and maps. An edge is often a
two-element set `#{u v}`, so it can be a set member or a map key. The examples
thread the state of each algorithm through `loop` and function arguments.

| Example | Graph type | Algorithm |
|---|---|---|
| [connected-components.tl](connected-components.tl) | list of edge pairs | graph traversal that counts connected components |
| [all-paths.tl](all-paths.tl) | map from each vertex to its set of neighbors | lists every simple path between two vertices |
| [bron-kerbosch.tl](bron-kerbosch.tl) | set of `#{u v}` edges | Bron–Kerbosch: lists every maximal clique |
| [kruskal.tl](kruskal.tl) | set of `#{u v}` edges | randomized Kruskal: builds a spanning forest and checks for cycles |
| [ford-fulkerson.tl](ford-fulkerson.tl) | map from `[from to]` to capacity | Ford–Fulkerson: maximum flow through augmenting paths in the residual graph |
| [planarity.tl](planarity.tl) | set of `#{u v}` edges | Wagner's theorem: searches deletions and contractions for a K₅ or K₃,₃ minor |
| [stoer-wagner.tl](stoer-wagner.tl) | map from `#{u v}` to weight | Stoer–Wagner: global minimum cut by repeated maximum-adjacency phases and vertex contraction |

## Number theory and combinatorics

| Example | Shows |
|---|---|
| [moebius.tl](moebius.tl) | the Möbius function from its additive recursion, with the table of values passed through `loop` |
| [elliptic-curves.tl](elliptic-curves.tl) | modular exponentiation, the Legendre symbol, and counting the points of a curve over a finite field |
| [centralizers.tl](centralizers.tl) | counts unlabeled simple graphs from permutation cycle types and Burnside's lemma |
| [polya.tl](polya.tl) | Pólya counting: necklaces and bracelets from the cycle index of the cyclic and dihedral groups, checked against the totient formula |
| [partitions.tl](partitions.tl) | partition numbers from Euler's pentagonal recurrence, checked against a second recurrence and Ramanujan's congruence mod 5 |
| [primality.tl](primality.tl) | trial division, Fermat and Miller–Rabin tests for integers of any size; Carmichael numbers by Korselt's criterion |
| [latin-squares.tl](latin-squares.tl) | counts Latin squares by backtracking, with row and column sets threaded through the search |
| [de-bruijn.tl](de-bruijn.tl) | De Bruijn sequences from an Euler circuit (Hierholzer's algorithm) in the De Bruijn graph |
| [chromatic.tl](chromatic.tl) | chromatic polynomials by deletion and contraction, memoized with `defun-mem`; polynomials are coefficient vectors; includes the cube and the Petersen graph |

## A larger program

[prover.tl](prover.tl) is a natural-deduction prover. It parses formulas,
searches for proofs, and passes its state explicitly instead of mutating it.
Give it a problem file, with the premises and the conclusion:

```sh
./tau examples/prover.tl examples/prover-example.nd
```

[prover-example.nd](prover-example.nd) shows the input format.
