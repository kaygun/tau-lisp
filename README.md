# tau-lisp

A small, immutable-by-default Lisp-1 written in C11. It was inspired by
[sectorlisp](https://github.com/jart/sectorlisp)'s eval/apply core, and adds:

- pattern matching in `let`, `loop`, function parameters, and `match`
- literals for vectors `[...]`, sets `#{...}`, and hash maps `{...}`
- lexical scope plus **named closures**: names a function leaves free are
  supplied at the call site with `with-closure`
- tail-call elimination and Clojure-style `loop` / `recur`
- **holes** for partial application, `(map (+ 10 _) xs)`, and a hole-based
  threading macro `->`
- **modules** with Python-style imports: `(import (mean (stddev sd) :from stats))`
- `try` / `catch` / `finally`, with any value as an error
- `(format "x = ~a" x)` and a `string` module
- an `io` module: `with-open` for files, pipes and devices (text or bytes), and
  `with-process` for reading a command's output, with its stderr, as a stream
- persistent hash-trie maps and sets, integers and floats
- a core library written in tau-lisp itself (`lib/core.tl`)

```lisp
(defun area (shape)
  (match shape
    ({:type :circle :r r} (* pi r r))
    ({:type :rect :w w :h h} (* w h))))

(print (map area [{:type :circle :r 1.0} {:type :rect :w 3 :h 4}]))
;; [3.141592653589793 12]
```

## Building and running

Requirements: a C11 compiler, GNU Make, and the Boehm GC (`libgc`).

```sh
make              # builds ./tau
make test         # runs tests/test.tl against tests/expected.txt
make bench        # micro-benchmarks
./tau             # REPL (use `rlwrap ./tau` for line editing)
./tau a.tl b.tl   # runs files in order; stops at the first error
```

## Examples

Each program in `examples/` runs on its own, e.g. `./tau examples/queens.tl`.
`stats.tl` is a module, imported by `modules.tl`.

| File | Shows |
|---|---|
| `fizzbuzz.tl` | `cond`, `match` on vectors, `loop`/`recur`, `map` |
| `symbolic.tl` | symbolic differentiation with quoted patterns, guards, and quasiquote |
| `closures.tl` | named closures, `extend-closure`, lexical bindings winning over a closure; ends with a deliberate unbound-symbol error |
| `sets.tl` | prime sieve, set algebra, a word-frequency map |
| `queens.tl` | N-queens by backtracking over vectors |
| `macros.tl` | holes, `->` threading, a macro that generates map literals |
| `modules.tl` | importing the `stats.tl` module: qualified names, an alias, selected names |
| `io.tl` | files with `with-open`, processes with `with-process`, `slurp`, `spit`, `run` |
| `strings.tl` | `format`, parsing a config file with `split`/`strip`, a word count |

## Syntax

| Form | Meaning |
|---|---|
| `42`, `-7` | integer (64-bit) |
| `1.5`, `-0.25`, `1e3` | float (double) |
| `"text"` | string; escapes `\n`, `\t`, `\"`, `\\` |
| `foo`, `+`, `list->vec` | symbol |
| `:name` | keyword (evaluates to itself) |
| `nil`, `t` (`true`) | false/empty, and true. `nil` is the only false value |
| `(a b c)`, `(a . b)` | list, dotted pair |
| `[1 2 3]` | vector |
| `#{1 2 3}` | set |
| `{:a 1 :b 2}` | hash map |
| `'x` | `(quote x)` |
| `` `x ``, `,x`, `,@x` | quasiquote, unquote, unquote-splicing |
| `; ...` | comment to end of line |

Elements of vector, set, and map literals are evaluated: `[1 (+ 1 1)]` gives
`[1 2]`. Quoting a literal keeps it as written. Quasiquote works inside every
kind of literal:

```lisp
(def x 5)
`(a ,x ,@(list 1 2))   ; (a 5 1 2)
`[v ,x ,@[7 8]]        ; [v 5 7 8]
`{:k ,x}               ; {:k 5}
`#{,x 6}               ; #{5 6}
```

## Immutability

There is no assignment. Every collection operation returns a new value and
leaves the original unchanged:

```lisp
(def v [1 2 3])
(assoc v 0 :z)   ; [:z 2 3]
v                ; [1 2 3]
```

`def` binds a top-level name. It is meant for definitions, and redefining a
name is allowed so that the REPL stays usable. Special-form names (`if`,
`let`, `match`, ...; see [Special forms](#special-forms)) cannot be redefined.

## Definitions and functions

```lisp
(def name expr)                      ; top-level binding
(lambda (params) body...)            ; anonymous function
(lambda name (params) body...)       ; function that can refer to itself as `name`
(defun name (params) body...)        ; = (def name (lambda name (params) body...))
(defmacro name (params) body...)     ; = (def name (macro name (params) body...))
```

Parameter lists are patterns (see below), so destructuring works directly:

```lisp
(defun swap ([a b]) [b a])
(defun total ((x & xs) acc) ...)
(lambda (& args) args)               ; variadic
```

Macros receive their arguments unevaluated. The form they return is then
evaluated in place. Macros are not hygienic. Each call site is expanded once:
the expansion replaces the call in the code, so a macro in a loop or a
function body costs nothing after its first evaluation. (Redefining a macro
therefore doesn't change code that has already run. `eval` works on a copy of
its form, so evaluating quoted data never changes it.)

```lisp
(defmacro unless (c & body) `(if ,c nil (do ,@body)))
```

## Holes

A call with `_` in argument positions is a function of the missing arguments:
`(f a _)` means "call `f` with `a` and the argument I'll get later".

```lisp
(map (+ 10 _) [1 2 3])          ; [11 12 13]
(filter (< 2 _) '(1 2 3 4))     ; (3 4): elements greater than 2
((- _ _) 10 3)                  ; 7: each hole is the next parameter
((assoc {} _ _) :a 1)           ; {:a 1}
```

- `f` and the other arguments are **evaluated when the hole form is**, and
  their values are captured: `(map (* k _) xs)` multiplies by the value `k` had
  when the hole function was made.
- A hole belongs to the call it appears in directly. In `(f (g _))`, the hole
  makes `(g _)` a function, and that function is what `f` receives.
- Each `_` is a separate parameter, so `(* _ _)` takes two arguments. When an
  argument is needed twice, or inside a nested call, write a `lambda`.
- In patterns (`let`, `match`, parameters), `_` still means "match anything";
  holes apply only to function calls.

## Threading with `->`

`(-> x form ...)` passes a value through a sequence of forms. Each form's
holes receive the previous value, so any argument position works. A bare
function name `f` means `(f _)`.

```lisp
(-> 5 (+ 1 _) (* 2 _) (- 100 _))                 ; 88
(-> 3 (* _ _) inc)                               ; 10: both holes get 3
(-> [1 2 3] (map (* 10 _) _) (foldl + 0 _))      ; 60
```

- The value is computed once, even when a form uses it in several holes:
  `->` expands to a sequential `let`.
- Only holes directly in a form are filled. In `(map (* 10 _) _)`, the first
  `_` belongs to `(* 10 _)`, which stays a function.
- A form without a hole is an error, so a missing hole is never filled in
  silently at a guessed position.

## Special forms

| Form | Description |
|---|---|
There are 12 special forms; everything else is a function or a macro.

| Form | Description |
|---|---|
| `(quote x)`, `(quasiquote x)` | `x`, unevaluated (`'x`); a template (`` `x ``) |
| `(if c then [else])` | conditional |
| `(do e1 e2 ...)` | sequence; returns the last value |
| `(let ((pat expr) ...) body...)` | sequential pattern bindings |
| `(match e (pat [:when guard] body...) ...)` | first matching clause wins |
| `(lambda ...)`, `(macro ...)` | function and macro values |
| `(recur e ...)` | re-enter the enclosing function with new arguments |
| `(def name expr)` | top-level definition |
| `(closure [name] ((pat expr) ...))` | create a named closure |
| `(with-closure C body...)` | evaluate `body` with `C` supplying free names |

These core-library macros look like special forms:

| Macro | Description |
|---|---|
| `(cond (test body...) ... (else body...))` | multi-way conditional |
| `(and a b ...)`, `(or a b ...)` | short-circuit; returns the deciding value |
| `(loop ((pat init) ...) body...)` | loop with pattern bindings; `recur` restarts it |
| `(when c body...)`, `(unless c body...)` | one-armed conditionals |
| `(-> x form ...)`, `(try ...)`, `(import ...)`, `defun`, `defmacro` | see their sections |

## Pattern matching

`let`, `loop`, function parameters, and `match` all use the same patterns:

| Pattern | Matches |
|---|---|
| `x` | anything, and binds it to `x` |
| `_` | anything, binds nothing |
| `42`, `"s"`, `:kw`, `nil`, `t` | an equal value |
| `'sym`, `'(a b)` | the quoted value |
| `(p1 p2)` | a list of exactly two elements |
| `(p1 & rest)`, `(p1 . rest)` | a list of at least one element; `rest` gets the tail |
| `[p1 p2]`, `[p1 & rest]` | a vector; `rest` is bound to a vector |
| `{:k p ...}` | a map that contains each listed key, with each value matching its pattern |

Patterns nest:

```lisp
(let (((a b & rest) '(1 2 3 4))
      ([c _ d]      [10 20 30])
      ({:name n}    {:name "ada" :age 36}))
  (list a b rest c d n))       ; (1 2 (3 4) 10 30 "ada")
```

A variable that appears more than once in a pattern must match equal values
each time, so `(x x)` matches `(1 1)` but not `(1 2)`, and `{:min v :max v}`
matches only a map whose two values are equal. (This applies within one
pattern; binding a name that an outer scope already has just shadows it.)

```lisp
(match expr
  (('- e e) 0)                  ; x - x is 0, for any equal subexpressions
  (('* 1 e) e)
  (e e))
```

In `let`, a pattern that fails to match is an error. In `match`, it moves on
to the next clause. A `:when` guard runs with the clause's bindings in scope:

```lisp
(defun classify (x)
  (match x
    (0 :zero)
    ([_ _] :pair)
    ({:type :circle :r r} (* 3 r r))
    (n :when (< n 0) :negative)
    (_ :other)))
```

Set patterns are not supported.

## Scope and named closures

**Scope is lexical.** A function sees its parameters and the variables in
scope where it was written (or created, for a `lambda`), as in Scheme or
Clojure. The local variables of whoever *calls* a function are not visible to
it, and a returned lambda keeps the variables it was created with:

```lisp
(defun adder (n) (lambda (x) (+ x n)))
((adder 1) 2)                       ; 3
(map (adder 10) [1 2])              ; [11 12]
```

**Named closures supply the free names.** A name that a function leaves free
(not bound lexically) is looked up in the *current closure*, set at the call
site with `with-closure`, and then among the top-level definitions:

```lisp
(defun scaled (v) (* v factor))     ; factor is free

(def factor 100)
(scaled 2)                          ; 200  (top-level factor)
(let ((factor 3)) (scaled 2))       ; 200  (the caller's local is not seen)

(closure tripler ((factor 3)))
(closure tenx ((factor 10) (offset 1)))
(with-closure tripler (scaled 2))                ; 6
(with-closure tenx (+ offset (scaled 2)))        ; 21: the body's free names too
(with-closure tenx (map scaled [1 2]))           ; [10 20]: also through map

(defun needs-y () (+ y 1))
(with-closure tripler (needs-y))    ; error: unbound symbol: y
```

So the lookup order for a name is: **lexical bindings, then the current
closure, then the top-level definitions.** A function's own lexical bindings
win over the closure:

```lisp
(defun pricer (rate) (lambda (amount) (* amount (+ 1 rate))))
(def us-price (pricer 0))
(with-closure (closure ((rate 5))) (us-price 100))   ; 100: rate is lexical
```

The current closure applies for the dynamic extent of the `with-closure`
body, including every function called from it; when the body finishes, or an
error leaves it, the previous closure is restored.

Closures are values:

| Function | Description |
|---|---|
| `(closure name ((pat expr) ...))` | define a named closure (bindings are patterns) |
| `(closure ((pat expr) ...))` | anonymous closure |
| `(extend-closure C {:sym val ...})` | a new closure with extra or overriding bindings |
| `(closure->map C)` | the closure's visible bindings as a map (an overridden binding appears once, with its newest value) |

```lisp
(with-closure (extend-closure tenx {:factor 7}) (scaled 2))   ; 14
```

## Tail calls and `loop` / `recur`

Every tail position (in `if`, `do`, `let`, `match`, and function bodies, and
so in `cond`, `and`, `or`, and `loop`, which expand into them) is evaluated
iteratively. Tail calls, including mutually recursive ones, run in constant
stack space.

`(recur e ...)` re-enters the enclosing function, matching its arguments
against the function's parameters. `loop` is a macro for an immediately called
local function: `(loop ((pat init) ...) body...)` calls a function `%loop` with
parameters `(pat ...)` on the `init`s, so `recur` in its body restarts the
loop. The `init`s are evaluated like function arguments, each in the
surrounding scope (not seeing the patterns before them):

```lisp
(loop ((i 0) (acc []))
  (if (= i 5) acc (recur (+ i 1) (conj acc (* i i)))))     ; [0 1 4 9 16]

(defun count-down (n acc)
  (if (= n 0) acc (recur (- n 1) (+ acc 1))))

(loop (((x & xs) '(1 2 3 4)) (sum 0))
  (if (= xs nil) (+ sum x) (recur xs (+ sum x))))           ; 10
```

A `recur` that is not in tail position is an error. Inside `with-closure`,
`recur` still restarts the enclosing function.

## Numbers

Arithmetic stays in integers until a float is involved.

| Function | Notes |
|---|---|
| `+ - * /` | variadic. `(- x)` negates. `/` returns an int when the division is exact, otherwise a float: `(/ 6 3)` gives `2`, `(/ 1 2)` gives `0.5` |
| `quot`, `mod` | integer quotient. `mod` also works on floats |
| `< > <= >=` | numeric comparison chains; ints and floats mix freely |
| `==` | numeric equality: `(== 1 1.0)` is `t` |
| `float`, `int` | convert (`int` truncates toward zero) |
| `floor ceil round abs` | the first three return ints |
| `inc`, `dec` | add or subtract 1 |
| `sqrt exp log sin cos tan atan` | return floats |
| `pow` | exact for a non-negative integer exponent, otherwise a float |
| `pi` | constant |

## Equality and types

- `(= a b ...)` is structural equality. Sets and maps compare without regard to
  order. Ints and floats are never `=`: `(= 1 1.0)` is `nil`. Use `==` for
  numbers.
- `(not x)`, `(atom? x)`, `(identity x)`
- Type predicates: `number?`, `string?`, `symbol?`, `list?` (a non-empty
  list; `nil` is not one), `vector?`, `set?`, `map?`, `fn?`
- `(type x)` returns a keyword: `:nil :bool :int :float :symbol :string :list
  :vector :set :map :fn :closure :macro`.

## Collections

| Function | Description |
|---|---|
| `cons car cdr list` | pairs and lists (`car`/`cdr` of `nil` is `nil`) |
| `vector`, `hash-set`, `hash-map` | constructors |
| `(count c)` | length of a list, vector, set, map, or string |
| `(get c k [default])` | vector or list index, map key, or set member |
| `(c k)` | collections are callable: `([1 2 3] 0)`, `({:a 1} :a)`, `(#{1} 1)` |
| `(contains? c k)` | vector index, map key, or set member |
| `(assoc c k v ...)` | map put, or vector set (index = count appends) |
| `(dissoc m k ...)`, `(disj s x ...)` | remove map keys or set members |
| `(conj c x ...)` | list: prepend; vector: append; set: add; map: add `[k v]` |
| `keys`, `vals` | lists of a map's keys and values |
| `(seq c)` | any collection as a list; a map gives `[k v]` entries |
| `reverse` | reversed list |
| `(into to from)` | `conj` every element of `from` onto `to`: `(into #{} [1 1 2])` gives `#{1 2}` |
| `(range end)`, `(range start end [step])` | list of integers |

### `cons` versus `conj`

`cons` always builds a pair, whatever its second argument is, so `car` and
`cdr` take apart exactly what `cons` put together. `conj` adds elements to a
collection and returns a collection of the same kind, adding where it is cheap
for that kind:

| `x` | `(cons 0 x)` | `(conj x 0)` |
|---|---|---|
| `'(1 2)` | `(0 1 2)` | `(0 1 2)` |
| `[1 2]` | `(0 . [1 2])` | `[1 2 0]` |
| `#{1 2}` | `(0 . #{1 2})` | `#{0 1 2}` |
| `{:a 1}` | `(0 . {:a 1})` | error: map entries must be `[k v]`; `(conj {:a 1} [:b 2])` gives `{:a 1 :b 2}` |

On lists, `conj` is `cons` with the arguments flipped (and it accepts several
elements). Use `cons` to build lists and code, and `conj` in code that works
on any collection, for example `(foldl conj #{} xs)`.

### Higher-order functions

| Function | Description |
|---|---|
| `(map f c ...)` | apply `f` element-wise; stops at the shortest collection |
| `(filter pred c)` | keep the elements where `pred` is true |
| `(foldl f init c)` | `(f (f (f init x1) x2) x3)` |
| `(foldr f init c)` | `(f x1 (f x2 (f x3 init)))` |
| `(apply f a ... coll)` | call `f` with the spread arguments |

Maps and sets iterate (and print) in **hash order**, not insertion order:
`{:a 1 :b 2}` may print as `{:b 2 :a 1}`. The order is the same on every run.

`map` and `filter` keep the shape of their (first) collection: lists stay
lists, vectors stay vectors, sets stay sets. A map is traversed as `[k v]`
entries: `filter` on a map returns a map, and `map` on a map returns a list.

```lisp
(map + [1 2 3] [10 20 30 40])                  ; [11 22 33]
(filter (lambda ([k v]) (> v 1)) {:a 1 :b 2})  ; {:b 2}
(foldr cons nil [1 2 3])                       ; (1 2 3)
```

## Modules

A module is a file of definitions. `import` loads it and binds its names:

```lisp
(import mathx                                  ; names are mathx/square, mathx/answer, ...
        (geo.shapes g)                         ; module alias: g/area, ...
        (square (bump-square bs) :from mathx)  ; bind square, and bs for bump-square
        (* :from mathx))                       ; bind every name mathx defines
```

| Clause | Effect |
|---|---|
| `m` | load module `m`; use its names as `m/name` |
| `(m alias)` | also make every `m/name` available as `alias/name` |
| `(a (b c) ... :from m)` | bind `a` to `m/a` and `c` to `m/b` |
| `(* :from m)` | bind every name `m` defines |

- **Finding modules.** Built-in modules (currently `io` and `string`) are compiled into the
  interpreter and found first. Otherwise module `m` is the file `m.tl`, and
  `geo.shapes` is `geo/shapes.tl`. It's searched for in the directory of the
  script being run, then the current directory, then each directory in
  `$TAU_PATH` (colon-separated). A module is loaded once, however often it's
  imported.
- **What a module defines.** Its top-level `def`, `defun`, `defmacro`, and
  `closure` names. They're stored as `m/name`, and every use of them in the
  module's code is renamed accordingly before the code runs. Quoted data is not
  renamed. As a result:
  - helpers stay private: a module's `sum` doesn't clash with yours unless you
    import it;
  - a macro's template refers to the module's own functions wherever the macro
    is expanded;
  - a module can define a name such as `map` without affecting other code
    (inside that module, it hides the core `map`).
- **Imports inside a module** bind names qualified by that module, so they
  don't leak into the importer, and they run before the module's other forms.
  Put them at the module's top level.
- Imported names are bound to the values at import time.
- Names defined by your own macros (anything other than the four forms above)
  are not detected, and stay global.
- **Core names are protected.** The core library is itself a module, `core`:
  every built-in name is also available as `core/name`, and the library and all
  modules refer to `core/...` internally. So if your code redefines `map` or
  `reverse`, or imports a module's `map` with `(* :from m)`, your own code sees
  the new definition, but the library and other modules keep working. (A
  consequence: library functions print as `#<fn core/reverse>`.)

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

## The core library

Part of the language is written in tau-lisp itself, in `lib/core.tl`. The
Makefile compiles it into the interpreter as a string, and it is loaded at
startup. It defines `defmacro`, `defun`, `cond`, `and`, `or`, `loop`, `when`,
`unless`, `->`, `try`, `import`, `not`, the type predicates,
`atom?`, `list`, `identity`, `inc`, `dec`, `abs`, `reverse`, `foldr`, `into`,
`vector`, `hash-set`, `hash-map`, `keys`, and `vals`. Functions that do a lot of
work per call (`map`, `filter`, `foldl`, `range`, `apply`, `format`) stay in
C. `import` and `try` are in the library too, over small C primitives
(`read-file`, `eval`, `symbol`, the module search; `%try`). The built-in
modules `io` and `string` are written the same way, in `lib/io.tl` and
`lib/string.tl`.

**Reserved names.** Names starting with `%` (such as `%load-module`) are
internal to the library and the interpreter; don't define `%` names in your
own code.

## Output, strings, errors, files

| Function | Description |
|---|---|
| `(print x ...)` | print readably (strings keep their quotes), then a newline |
| `(println x ...)` | print with strings raw, then a newline |
| `(str x ...)` | concatenate the printed forms into a string |
| `(format control x ...)` | build a string from directives (see [Strings](#strings)); with a stream first, write it there |
| `(error x ...)` | raise an error whose value is the message, the `x`s printed as by `str` |
| `(throw v)` | raise an error whose value is `v` (any value) |
| `(read-file "file.tl")` | every form in a file, as a list |
| `(eval form)` | evaluate a form at top level |
| `(symbol "name")` | the symbol with that name |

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
- `make bench` runs `bench/bench.tl`, a set of micro-benchmarks.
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
  | `prim_coll.c` | collections, `range`, `map`, `filter`, `foldl` |
  | `prim_misc.c` | equality, types, output, errors (`%try`, `throw`, `%unwind-protect`), closures, `apply` |
  | `prim_io.c` | streams over files, devices and processes |
  | `prim_str.c` | `format`, and string functions for the `string` module |
  | `main.c` | REPL, file runner, `read-file`, `eval`, `symbol`, module search, loading the core library |
  | `../lib/core.tl` | the core library, in tau-lisp |
  | `../lib/io.tl` | the built-in `io` module |
  | `../lib/string.tl` | the built-in `string` module |
