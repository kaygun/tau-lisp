# Language reference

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
- `(compare a b)` gives -1, 0, or 1, ordering any two values (see
  [the `seq` module](libraries.md#the-seq-module)); `sort` uses it by default.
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

- **Finding modules.** Built-in modules (currently `io`, `string`, `seq`, `test`, `random`, `time` and `regex`) are compiled into the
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
