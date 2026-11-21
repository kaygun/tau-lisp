# Modules

A module is a file of definitions. `import` loads it and binds its names. The
modules that ship with tau-lisp are described in the
[library reference](libraries.md); this page covers importing and writing
modules.

## Importing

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

Imported names are bound to the values at import time. A module is loaded
once, however often it is imported.

## Finding modules

The built-in modules are compiled into the interpreter and are found first.
Otherwise module `m` is the file `m.tl`, and `geo.shapes` is `geo/shapes.tl`.
It is searched for in the directory of the script being run, then the current
directory, then each directory in `$TAU_PATH` (colon-separated).

## Writing a module

A module is a file of top-level forms. For example, `stats.tl`:

```lisp
(import ((sum total) :from seq))          ; a private import
(defun mean (xs) (/ (total xs) (count xs)))
(defmacro timed (label e)                 ; the template uses this module's mean
  `(let ((r ,e)) (println ,label (mean [r r])) r))
```

**What a module defines** is its top-level `def`, `defun`, `defun-mem` and
`defmacro` names. They are stored as `m/name`, and every use of them in the
module's code is renamed accordingly before the code runs. Quoted data is not
renamed. As a result:

- helpers stay private: a module's `sum` doesn't clash with yours unless you
  import it;
- a macro's template refers to the module's own functions wherever the macro
  is expanded, so `(stats/timed "x" 42)` calls `stats/mean` even where `mean`
  means something else;
- a module can define a name such as `map` without affecting other code
  (inside that module, it hides the core `map`).

**Imports inside a module** bind names qualified by that module, so they don't
leak into the importer, and they run before the module's other forms. Put them
at the module's top level.

Names defined by your own macros (anything other than the forms above) are not
detected, and stay global.

## The core module

The core library is itself a module, `core`: every built-in name is also
available as `core/name`, and the library and all modules refer to `core/...`
internally. So if your code redefines `map` or `reverse`, or imports a
module's `map` with `(* :from m)`, your own code sees the new definition, but
the library and other modules keep working. (A consequence: library functions
print as `#<fn core/reverse>`.)
