# Library reference

These modules ship with the interpreter and are loaded with `import` (see
[Modules](modules.md)), for example `(import seq)` or
`(import (sort group-by :from seq))`. Their names are then `seq/sort`, and so
on, unless imported by name.

| Group | Module | Contents |
|---|---|---|
| Data | [`seq`](#the-seq-module) | sorting, grouping, slicing and combining sequences |
| | [`set`](#the-set-module) | set algebra, power sets, subsets and products |
| | [`math`](#the-math-module) | divisibility, modular arithmetic, binomials, primes |
| | [`string`](#the-string-module) | splitting, stripping, searching and replacing in strings |
| System | [`io`](#the-io-module) | files, devices, pipes and processes as streams |
| | [`regex`](#the-regex-module) | POSIX extended regular expressions |
| | [`random`](#the-random-module) | pseudo-random numbers and choices |
| | [`time`](#the-time-module) | clocks, durations and sleeping |
| Testing | [`test`](#the-test-module) | unit tests |

## The `seq` module

Functions that pick out elements return a vector for a vector and a list
otherwise.

| Function | Description |
|---|---|
| `(first c)`, `(second c)`, `(last c)`, `(rest c)` | elements; `rest` is a list |
| `(take n c)`, `(drop n c)`, `(take-while p c)`, `(drop-while p c)` | prefixes and suffixes |
| `(partition n c)`, `(partition-all n c)` | chunks of `n` (`partition-all` keeps a short last chunk) |
| `(zip c ...)`, `(concat c ...)`, `(mapcat f c ...)`, `(flatten c)` | combine collections |
| `(repeat n x)`, `(remove p c)`, `(distinct c)` | `n` copies; the elements where `p` fails; first occurrences |
| `(find-first p c)`, `(index-of x c)`, `(any? p c)`, `(every? p c)` | searching |
| `(sort c [less])`, `(sort-by key c [less])` | stable sorts; `less` is a function of two values, true when the first goes first |
| `(group-by f c)`, `(frequencies c)` | maps from `(f x)` to a vector of elements, and from elements to counts |
| `(sum c)`, `(min c)`, `(max c)` | by `+` and by `compare` |

```lisp
(sort [3 1 2])                                 ; [1 2 3]
(sort [3 1 2] >)                               ; [3 2 1]
(sort-by count ["ccc" "a" "bb"])               ; ["a" "bb" "ccc"]
(group-by (mod _ 3) (range 7))                 ; {0 [0 3 6] 1 [1 4] 2 [2 5]}
```

The default order is that of [`compare`](core.md#equality-and-types), which
orders any two values.

## The `set` module

Arguments can be any collections; results are sets.

| Function | Description |
|---|---|
| `(union c ...)`, `(intersection c c ...)`, `(difference c c ...)` | `difference` removes the later collections from the first |
| `(symmetric-difference a b)` | the elements in exactly one of `a` and `b` |
| `(subset? a b)`, `(superset? a b)`, `(disjoint? a b)` | tests |
| `(power-set c)`, `(subsets c k)` | all subsets; the subsets with `k` elements |
| `(product c ...)` | the set of vectors `[x1 x2 ...]` with `xi` from the i-th collection |
| `(partition-by f c)` | a map from each `(f x)` to the set of those `x` |

```lisp
(set/intersection #{1 2 3} [2 3 4])            ; #{2 3}
(set/subsets [1 2 3] 2)                        ; #{#{1 2} #{1 3} #{2 3}}
(set/product [0 1] [:a])                       ; #{[0 :a] [1 :a]}
```

## The `math` module

Integer functions. They work on integers of any size, with fast paths for
64-bit ones. Results mod `m` lie in `[0, m)`.

| Function | Description |
|---|---|
| `zero? pos? neg? even? odd?` | tests |
| `(min x ...)`, `(max x ...)` | of numbers (`seq/min` and `seq/max` take one collection) |
| `(gcd n ...)`, `(lcm n ...)` | non-negative; `(gcd)` is 0, `(lcm)` is 1 |
| `(ext-gcd a b)` | `[g x y]` with `g = gcd(a, b) = a x + b y` |
| `(mod-mul a b m)`, `(mod-exp b e m)` | `a b mod m`; `b^e mod m` for `e >= 0` |
| `(mod-inverse a m)` | `x` with `a x = 1 mod m`, or `nil` |
| `(crt [r1 m1] [r2 m2] ...)` | Chinese remainder theorem: `[r m]` with `m` the lcm of the moduli, or `nil` if the congruences conflict |
| `(factorial n)`, `(binomial n k)` | exact |
| `(isqrt n)` | the largest `r` with `r * r <= n` |
| `(prime? n)` | Miller-Rabin with the 12 prime bases up to 37: exact for `n` below 3.3·10²⁴, and a strong probable-prime test beyond that |
| `(prime-factors n)`, `(divisors n)`, `(totient n)` | factors with repetition, in order; sorted divisors; Euler's phi |

```lisp
(math/crt [2 3] [3 5] [2 7])                   ; [23 105]
(math/binomial 60 30)                          ; 118264581564861424
(math/prime? 9223372036854775783)              ; t: the largest prime below 2^63
```

If you import `min` and `max` from both `math` and `seq` with `(* :from ...)`,
the later import wins; import one of them by name or use the qualified forms.

## The `string` module

| Function | Description |
|---|---|
| `(split s)`, `(split s sep)` | split on runs of whitespace (ignoring it at the ends), or on each `sep`: `(split "a,,b" ",")` gives `("a" "" "b")` |
| `(strip s [chars])`, `lstrip`, `rstrip` | remove whitespace (or the given characters) from both ends, the left, or the right |
| `(lower s)`, `(upper s)` | change the case of ASCII letters |
| `(replace s old new)` | replace every occurrence of `old` |
| `(join sep xs)` | the `xs`, printed as by `str`, with `sep` between them |
| `(find s sub [start])` | the index of `sub` at or after `start`, or `nil` |
| `(starts-with? s x)`, `(ends-with? s x)` | prefix and suffix tests |
| `(substring s start [end])` | the bytes from `start` up to `end`; negative indices count from the end |
| `(chars s)` | the characters, as one-character strings |
| `(to-number s)` | an int or float, or `nil` if `s` isn't a number |

Strings are byte strings: `count`, `find`, and `substring` count bytes, and
`lower`/`upper` change ASCII letters only. `str` and `format`, in the core,
build strings from any values, and `=` compares them.

## The `io` module

`(import io)` gives streams over files, devices, pipes, and child processes.

```lisp
(import (with-open with-process read-line write-line read-lines errors :from io))

(with-open ((in "data.txt")                ; :read is the default mode
            (out "copy.txt" :write))       ; also :append and :update
  (write-line out (read-line in)))         ; both streams are closed afterwards

(with-process (p ["ls" "-1" "/"])          ; a vector of words: no shell
  (read-lines p))                          ; the command's output (and stderr)
(with-process (p "make" :stderr :separate) ; keep stderr apart from the output
  [(read-lines p) (errors p)])
(with-process (p "sort > out.txt" :write)  ; a string runs through sh -c
  (write-line p "b") (write-line p "a"))   ; :write feeds the command's input
```

`with-open` takes `let`-style bindings `(name path option ...)` and closes the
streams in reverse order when its body finishes, **including when the body
raises an error** (which then continues to the nearest `try`, or the top
level). `with-process` binds one stream `(name command option ...)`; when its
body finishes, the stream is closed and the process is waited for. `(close p)`
inside the body returns the exit status (`127` if the command could not be
run); closing a stream again just returns the status again.

**Options** for files and processes:

| Option | Meaning |
|---|---|
| `:read` `:write` `:append` `:update` | the direction; `:read` is the default. Processes take `:read` (read their output) or `:write` (feed their input) |
| `:text`, `:binary` | a text stream (the default) or a byte stream |
| `:stderr :merge` | a process's stderr goes into the stream with its output. The default for `:read` |
| `:stderr :separate` | stderr is collected on its own, read with `(errors p)`. The default for `:write` |
| `:stderr :inherit` | stderr is left on the terminal |

**Text and byte streams** have separate operations; using one on the other
kind of stream is an error that names the right operation.

| Text streams | Byte streams (`:binary`) |
|---|---|
| `(read-line s)`: the next line without its newline, or `nil` at the end | `(read s [n])`: up to `n` bytes (default all) as a vector of values 0-255, or `nil` at the end |
| `(read-lines s)`: the remaining lines, as a list | `(write-bytes s bytes)`: write a vector or list of byte values |
| `(read-all s)`: the rest of the stream as a string | |
| `(write s x ...)`, `(write-line s x ...)`: write the `x`s, printed as by `str` | |

| Function | Description |
|---|---|
| `(open path option ...)`, `(spawn cmd option ...)` | open a stream directly (closed by `close`, or when garbage collected) |
| `(close s)`, `(flush s)`, `(binary? s)` | close (returns a process's exit status, 0 for a file); flush; test |
| `(errors p)` | what a process with `:stderr :separate` has written to stderr so far |
| `(slurp path)`, `(spit path x ...)` | read a whole file; write one |
| `(run cmd)` | run a command and return its output (with stderr) as a string |
| `stdin`, `stdout`, `stderr` | the standard streams; closing one is an error |

Devices are opened like files, e.g. `(open "/dev/null" :write)`.

**Errors.** Writes are buffered, so a write that fails (a full disk, or
`/dev/full`) may only be reported by `flush` or `close`. Both raise an error
then; `close` still closes the stream. Writing to a process that has exited
raises `write: cmd: Broken pipe` rather than stopping the interpreter, and the
process's exit status is still available from `close`. A negative byte count
for `read` is an error.

## The `regex` module

`regex` uses POSIX extended regular expressions over byte strings.

| Function | Description |
|---|---|
| `(matches? pattern string)` | whether the pattern occurs in the string |
| `(find pattern string)` | the first match as `[full-match capture-1 ...]`, or `nil`; unmatched optional captures are `nil` |
| `(replace pattern string replacement)` | replace every match with the literal replacement string |

`replace` does not expand capture references. Invalid patterns raise an error.

## The `random` module

`(import random)` provides pseudo-random values from the process-wide generator.
It is intended for ordinary program choices and simulations, not cryptographic
secrets.

| Function | Description |
|---|---|
| `(random)` | a float in `[0, 1)` |
| `(random-int n)` | a uniform integer in `[0, n)`; `n` must be from 1 to 2147483647 |
| `(seed! n)` | reset the generator from an integer seed |
| `(choice c)` | a random element, or `nil` for an empty collection |
| `(shuffle c)` | a shuffled vector of the collection's elements |

## The `time` module

Times are seconds, with fractional precision.

| Function | Description |
|---|---|
| `(now)` | wall-clock time as seconds since the Unix epoch |
| `(monotonic)` | a monotonic clock value, for measuring durations |
| `(sleep seconds)` | wait for a non-negative duration |
| `(elapsed f)` | call `f` with no arguments; `[result seconds]`, timed with the monotonic clock |

## The `test` module

```lisp
(import (deftest check check-error run-tests :from test))

(deftest arithmetic
  (check (= (+ 1 2) 3))
  (check-error (car 5)))

(run-tests)
```

- `(deftest name body...)` registers a test; `(run-tests)` runs the registered
  tests in order, prints `ok` or `FAIL` for each and a summary, and raises an
  error if any failed, so a script stops with exit status 1.
- `(check expr)` records a failure if `expr` is false. When `expr` calls a
  global function, the failure shows the evaluated call too:
  ```
    FAIL  failing
        (= (f 1) 3)
        got (= 2 3)
  ```
- `(check-error expr)` checks that `expr` raises an error.
- Checks after a failing one still run; an error that escapes a test ends that
  test and is reported as its failure.

The interpreter's own tests use this module; see
[Tests](implementation.md#tests-and-benchmarks).
