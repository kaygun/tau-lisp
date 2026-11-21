# Core functions

These are available everywhere without an import. Most are C primitives;
the rest are defined in tau-lisp in [`lib/core.tl`](../lib/core.tl) (see the
[implementation notes](implementation.md#the-core-library)). The special forms
and core macros (`if`, `let`, `cond`, `loop`, `try`, ...) are in the
[language reference](language.md#special-forms).

- [Numbers](#numbers)
- [Equality and types](#equality-and-types)
- [Collections](#collections)
- [Higher-order functions](#higher-order-functions)
- [Functions and memoization](#functions-and-memoization)
- [Output and formatting](#output-and-formatting)
- [Evaluation and errors](#evaluation-and-errors)

## Numbers

Arithmetic stays in integers until a float is involved.
Integers have no size limit: a result that does not fit in 64 bits becomes a
big integer, and shrinks back when it fits again. Both kinds are the same type,
`:int`, and the change is invisible except in speed: arithmetic on small
integers takes a fast path. `(pow 2 100)` is `1267650600228229401496703205376`.
Converting a big integer to a float rounds it, and an exponent too large to
compute with raises an error.

| Function | Notes |
|---|---|
| `+ - * /` | variadic. `(- x)` negates. `/` returns an int when the division is exact, otherwise a float: `(/ 6 3)` gives `2`, `(/ 1 2)` gives `0.5` |
| `quot`, `mod` | `(mod x y)` is never negative: it lies in `[0, abs(y))`, so `(mod -1 3)` gives `2`. `quot` is the matching integer quotient, so `x` = `y * (quot x y) + (mod x y)`: `(quot -1 3)` gives `-1`. For a positive `y` this is floor division. `mod` also works on floats |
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
- `(compare a b)` gives -1, 0, or 1, ordering any two values: numbers by
  value (an int before an equal float, NaN last), strings and symbols
  alphabetically, collections by their contents, and values of different kinds
  by kind. `seq/sort` uses it by default.
- `(not x)`, `(atom? x)` (anything but a non-empty list)
- Type predicates: `number?`, `string?`, `symbol?`, `list?` (a non-empty
  list; `nil` is not one), `vector?`, `set?`, `map?`, `fn?`
- `(type x)` returns a keyword: `:nil :bool :int :float :symbol :string :list
  :vector :set :map :fn :macro`.

## Collections

| Function | Description |
|---|---|
| `cons car cdr list` | pairs and lists (`car`/`cdr` of `nil` is `nil`) |
| `vector`, `hash-set`, `hash-map` | constructors |
| `(count c)` | length of a list, vector, set, map, or string |
| `(get c k [default])` | vector or list index, map key, or set member |
| `(c k [default])` | collections are callable: `([1 2 3] 0)`, `({:a 1} :a)`, `(#{1} 1)`. Calling a vector with an index outside it and no default is an error; `get` returns `nil` instead |
| `(contains? c k)` | vector index, map key, or set member |
| `(assoc c k v ...)` | map put, or vector set (index = count appends) |
| `(dissoc m k ...)`, `(disj s x ...)` | remove map keys or set members |
| `(conj c x ...)` | list: prepend; vector: append; set: add; map: add `[k v]` |
| `keys`, `vals` | lists of a map's keys and values |
| `(seq c)` | any collection as a list; a map gives `[k v]` entries |
| `reverse` | reversed list |
| `(into to from)` | `conj` every element of `from` onto `to`: `(into #{} [1 1 2])` gives `#{1 2}` |
| `(range end)`, `(range start end [step])` | list of integers |

Maps and sets iterate (and print) in **hash order**, not insertion order:
`{:a 1 :b 2}` may print as `{:b 2 :a 1}`. The order is the same on every run.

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

## Higher-order functions

| Function | Description |
|---|---|
| `(map f c ... [:type t])` | apply `f` element-wise; stops at the shortest collection |
| `(filter pred c [:type t])` | keep the elements where `pred` is true |
| `(foldl f init c)` | `(f (f (f init x1) x2) x3)` |
| `(foldr f init c)` | `(f x1 (f x2 (f x3 init)))` |

`map` and `filter` keep the shape of their (first) collection: lists stay
lists, vectors stay vectors, sets stay sets. A map is traversed as `[k v]`
entries: `filter` on a map returns a map, and `map` on a map returns a list.

The option `:type` picks the kind of result instead: `:list`, `:vector`,
`:set` or `:map` (for a map, `f` returns `[k v]` entries). It can go
anywhere after the function.

```lisp
(map + [1 2 3] [10 20 30 40])                  ; [11 22 33]
(map (* 2 _) (range 4) :type :vector)          ; [0 2 4 6]
(map (mod _ 3) [1 2 3 4] :type :set)           ; #{0 1 2}
(map (lambda ([k v]) [k (inc v)]) {:a 1} :type :map)   ; {:a 2}
(filter (lambda ([k v]) (> v 1)) {:a 1 :b 2})  ; {:b 2}
(foldr cons nil [1 2 3])                       ; (1 2 3)
```

## Functions and memoization

| Function | Description |
|---|---|
| `(apply f a ... coll)` | call `f` with the `a`s and then the elements of `coll` as arguments |
| `(identity x)` | `x` |
| `(memoize f)` | `f` with a cache; see below |

`(memoize f)` returns a function that computes `f` once for each list of
arguments and then returns the stored result (including `nil`). `defun-mem`
defines a memoized function; its recursive calls go through the cache:

```lisp
(defun-mem fib (n) (if (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))
(fib 90)                                       ; 2880067194370816120, at once
```

Only memoize pure functions. The cache is kept inside the function value, is
never visible to other code, and lasts as long as the function does.

## Output and formatting

| Function | Description |
|---|---|
| `(print x ...)` | print readably (strings keep their quotes), then a newline |
| `(println x ...)` | print with strings raw, then a newline |
| `(str x ...)` | concatenate the printed forms into a string |

`(format [stream] control arg ...)` returns a string with each directive in
`control` replaced, in order, by an argument. With a stream first, it writes
the string there and returns `nil`:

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

String functions such as `split`, `strip` and `join` are in the
[`string` module](libraries.md#the-string-module).

### How values print

`print` and `~s` write a value so that the reader reads it back: strings in
quotes with escapes, and collections with their literal syntax. Floats always
show a decimal point or exponent (`2.0`, `1e+30`), so they read back as
floats. Values that have no literal syntax print in angle brackets: `#<fn name>` for
functions, built-in or not (`#<fn anonymous>` for an unnamed one; a module
function that is an alias of a primitive prints with the primitive's name,
e.g. `string/split` as `#<fn %str-split>`), `#<macro name>`, and
`#<stream name>` or `#<binary-stream name>`, followed by `closed` once closed.

## Evaluation and errors

| Function | Description |
|---|---|
| `(error x ...)` | raise an error whose value is the message, the `x`s printed as by `str` |
| `(throw v)` | raise an error whose value is `v` (any value) |
| `(read-file "file.tl")` | every form in a file, as a list |
| `(eval form)` | evaluate a form at top level |
| `(symbol "name")` | the symbol with that name |
| `args` | the command-line arguments after the script, as a list of strings (`nil` in the REPL) |

`try`, which catches errors, is described under
[Errors](language.md#errors).
