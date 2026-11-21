# Language reference

The syntax and semantics of tau-lisp. The functions that are always
available are listed in the [core functions](core.md); `import` and the module
system are described in [Modules](modules.md), and the modules that ship with
tau-lisp in the [library reference](libraries.md).

## Syntax

| Form | Meaning |
|---|---|
| `42`, `-7`, `123456789012345678901234567890` | integer, of any size |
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
(defun-mem name (params) body...)    ; a memoized function (see memoize in the core functions)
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

There are 13 special forms; everything else is a function or a macro.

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
| `(try body... (catch pat handler...) (finally cleanup...))` | catch errors; see [Errors](#errors) |

These core-library macros look like special forms:

| Macro | Description |
|---|---|
| `(cond (test body...) ... (else body...))` | multi-way conditional |
| `(and a b ...)`, `(or a b ...)` | short-circuit; returns the deciding value |
| `(loop ((pat init) ...) body...)` | loop with pattern bindings; `recur` restarts it |
| `(when c body...)`, `(unless c body...)` | one-armed conditionals |
| `(-> x form ...)`, `(import ...)`, `defun`, `defun-mem`, `defmacro` | see their sections |

## Pattern matching

`let`, `loop`, function parameters, and `match` all use the same patterns:

| Pattern | Matches |
|---|---|
| `x` | anything, and binds it to `x` |
| `_` | anything, binds nothing |
| `42`, `"s"`, `:kw`, `nil`, `t` | an equal value |
| `'sym`, `'(a b)` | the quoted value |
| `(p1 p2)` | a list of exactly two elements |
| `(p1 & rest)`, `(p1 . rest)` | a list of at least one element; `rest` gets the tail. Exactly one pattern follows `&` |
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

## Scope

**Scope is lexical.** A function sees its parameters and the variables in
scope where it was written (or created, for a `lambda`), as in Scheme or
Clojure. The local variables of whoever *calls* a function are not visible to
it, and a returned lambda keeps the variables it was created with:

```lisp
(defun adder (n) (lambda (x) (+ x n)))
((adder 1) 2)                       ; 3
(map (adder 10) [1 2])              ; [11 12]
```

Names not bound in a function's lexical environment are resolved through their
top-level definitions. The caller's local variables are not visible to the
function.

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

A `recur` that is not in tail position is an error.

## Errors

An error is a value: the message string of a built-in error or of `error`, or
whatever was given to `throw`. `try` catches it:

```lisp
(try (car 5) (catch e (str "caught: " e)))        ; "caught: car: int is not a list"
(try (throw {:code 42}) (catch {:code c} c))      ; 42: the catch variable is a pattern
(try (risky) (catch e (log e) :fallback) (finally (cleanup)))
```

`(try body... (catch pat handler...) (finally cleanup...))` is a special form.
It evaluates `body`. If that raises an error that matches the pattern `pat`,
the handler runs with the pattern's bindings and its value is returned. An
error that does not match passes through `try` unchanged, so
`(catch {:code c} ...)` handles only maps with a `:code`. `finally` runs last
in every case, including when the handler itself raises an error. Both clauses
are optional, and a handler can raise again, with `throw` or `error`, to pass
the error outward.

The body runs while the handler is active, so it is never in tail position:
`recur` there is an error. Without `finally`, the handler *is* in tail
position, so it can `recur`, for example to retry:

```lisp
(defun fetch (attempt)
  (try (download attempt)
       (catch e (if (< attempt 3) (recur (inc attempt)) (throw e)))))
```

An uncaught error aborts the current top-level form. The REPL then continues; a script
stops with exit status 1.

## Modules

Code is organized in modules, loaded with `import`. They are described in
[Modules](modules.md).

## Names and pitfalls

- **Reserved literals.** `nil`, `t` and `true` are literals, not variables, so
  they cannot be bound: `(lambda (t) ...)` is a function that matches only the
  argument `t`. Use another name, such as `tuple` or `x`.
- **`_`** is "match anything" in a pattern and a hole in a call; it is never a
  variable.
- **`%` names** (such as `%load-module` or `%box`) are internal to the library
  and the interpreter. Don't define or rely on them.
- **Holes belong to the innermost call.** `(map (f (g _) 2) xs)` passes
  `(g _)`, a function, to `f`; write `(map (lambda (x) (f (g x) 2)) xs)`.
- **`cons` onto a vector** builds a dotted pair, `(0 . [1 2])`, not a longer
  vector; use `conj`, or `seq/concat` to join sequences. See
  [`cons` versus `conj`](core.md#cons-versus-conj).
- **Maps and sets are unordered.** They iterate and print in hash order, the
  same on every run but not insertion order; sort when order matters.
- **Ints and floats are different values.** `(= 1 1.0)` is `nil`; compare
  numbers with `==`.
