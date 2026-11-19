# Standard library reference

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
| `stdin`, `stdout`, `stderr` | the standard streams |

Devices are opened like files, e.g. `(open "/dev/null" :write)`.

## Strings

**Formatting.** `(format control arg ...)` returns a string with each
directive in `control` replaced, in order, by an argument:

```lisp
(format "x = ~a and y = ~a" 10 "str1")     ; "x = 10 and y = str1"
(format "~s has ~d items, ~,2f each~%" "box" 3 1.5)   ; "\"box\" has 3 items, 1.50 each\n"
(format io/stdout "done: ~a~%" result)       ; a stream first: write it there
```

| Directive | Meaning |
|---|---|
| `~a` | the argument printed as by `str` (strings raw) |
| `~s` | the argument printed readably, as by `print` (strings quoted) |
| `~d` | an integer |
| `~f`, `~,Nf` | a number as a float, with 6 or `N` decimals |
| `~%`, `~~` | a newline, a tilde |

Too few or too many arguments, or an unknown directive, is an error.

**The `string` module.** `(import string)` or, e.g.,
`(import (split strip upper :from string))`:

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
`lower`/`upper` change ASCII letters only. `str` builds strings from any
values, and `=` compares them.

## The `seq` module

`(import seq)` or, e.g., `(import (sort sort-by group-by :from seq))`. Functions
that pick out elements return a vector for a vector and a list otherwise.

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

The default order is that of `(compare a b)`, a core function returning -1, 0,
or 1: numbers by value, strings and symbols alphabetically, lists, vectors,
sets and maps by their contents, and values of different kinds by kind.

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

The interpreter's own unit tests, `tests/unit.tl`, use this module.

## The `random` module

`(import random)` provides pseudo-random values from the process-wide generator.
It is intended for ordinary program choices and simulations, not cryptographic
secrets.

| Function | Description |
|---|---|
| `(random)` | Float in `[0, 1)` |
| `(random-int n)` | Uniform integer in `[0, n)`; `n` must be from 1 to 2147483647 |
| `(seed! n)` | Reset the generator from an integer seed |
| `(choice c)` | A random element, or `nil` for an empty collection |
| `(shuffle c)` | A shuffled vector of the collection's elements |

## The `time` module

Times are seconds, with fractional precision.

| Function | Description |
|---|---|
| `(now)` | Wall clock time as seconds since the Unix epoch |
| `(monotonic)` | Monotonic clock value, suitable for measuring durations |
| `(sleep seconds)` | Wait for a non-negative duration |
| `(elapsed f)` | Return `[f's-result duration]` using the monotonic clock |

## The `regex` module

`regex` uses POSIX extended regular expressions over byte strings.

| Function | Description |
|---|---|
| `(matches? pattern string)` | Whether the pattern occurs in the string |
| `(find pattern string)` | First match as `[full-match capture-1 ...]`, or `nil`; unmatched optional captures are `nil` |
| `(replace pattern string replacement)` | Replace all matches with the literal replacement string |

`replace` does not expand capture references. Invalid patterns raise an error.

## The core library

Part of the language is written in tau-lisp itself, in `lib/core.tl`. The
Makefile compiles it into the interpreter as a string, and it is loaded at
startup. It defines `defmacro`, `defun`, `cond`, `and`, `or`, `loop`, `when`,
`unless`, `->`, `try`, `import`, `not`, the type predicates,
`atom?`, `list`, `identity`, `inc`, `dec`, `abs`, `reverse`, `foldr`, `into`,
`vector`, `hash-set`, `hash-map`, `keys`, and `vals`. Functions that do a lot of
work per call (`map`, `filter`, `foldl`, `range`, `apply`, `format`) stay in
C. `import` and `try` are in the library too, over small C primitives
(`read-file`, `eval`, `symbol`, the module search; `%try`). The built-in modules `io`, `string`, `seq`, `test`, `random`, `time`, and
`regex` are defined in `lib/`; system operations use C primitives where needed.

**Reserved names.** Names starting with `%` (such as `%load-module`) are
internal to the library and the interpreter; don't define `%` names in your
own code.
