; tau-lisp core library, compiled into the interpreter and loaded at startup.
;
; Names starting with `%` are internal to the library and the interpreter
; (including the `%1 %2 ...` parameters of hole functions); user code should
; not define them.

; ---------- definitions ----------
(def defmacro (macro defmacro (name params & body)
  `(def ,name (macro ,name ,params ,@body))))
(defmacro defun (name params & body)
  `(def ,name (lambda ,name ,params ,@body)))
; (defun-mem name (params) body...) defines a memoized function. The lambda
; is unnamed so that recursive calls go through the memoized global name.
(defmacro defun-mem (name params & body)
  `(def ,name (memoize (lambda ,params ,@body))))

; cond, and, or and loop are macros, not special forms
(defmacro cond (& clauses)                  ; (cond (test body...) ... (else body...))
  (if (= clauses nil)
      nil
      (let (((test & body) (car clauses)))
        (if (= test 'else)
            `(do ,@body)
            `(if ,test (do ,@body) (cond ,@(cdr clauses)))))))
(defmacro and (& xs)                        ; the first nil, else the last value (t if none)
  (cond ((= xs nil) t)
        ((= (cdr xs) nil) (car xs))
        (else `(if ,(car xs) (and ,@(cdr xs)) nil))))
(defmacro or (& xs)                         ; the first non-nil value, else nil
  (cond ((= xs nil) nil)
        ((= (cdr xs) nil) (car xs))
        (else `(let ((%or ,(car xs))) (if %or %or (or ,@(cdr xs)))))))
; (loop ((pat init) ...) body...) calls a local function %loop with the inits;
; (recur new ...) in its body re-enters it, as recur does in any function.
(defmacro loop (bindings & body)
  `((lambda %loop ,(map car bindings) ,@body) ,@(map (lambda (b) (car (cdr b))) bindings)))

; ---------- control ----------
(defmacro when (c & body) `(if ,c (do ,@body) nil))
(defmacro unless (c & body) `(if ,c nil (do ,@body)))

; (-> x (f _ a) (g b _ _) h) threads a value through forms: every hole `_`
; in a form receives the previous value (computed once), and a bare function
; h means (h _). The holes mark the place, so any argument position works.
(defun %fill (%form)
  (cond ((atom? %form) (list %form '%v))
        ((%any? (lambda (%x) (= %x '_)) %form) (map (lambda (%x) (if (= %x '_) '%v %x)) %form))
        (else (error "->: form has no hole: " %form))))
(defmacro -> (x & forms)
  `(let ((%v ,x) ,@(map (lambda (%f) (list '%v (%fill %f))) forms)) %v))

; (try body... (catch e handler...) (finally cleanup...)), catch and finally
; both optional. An error raised in body (a message string from error or an
; internal error, or any value given to throw) is bound to e, which may be a
; pattern, and the handler's value is returned. finally runs last, whether or
; not an error occurred or the handler raised one.
(defun %clause? (%f %head) (and (list? %f) (= (car %f) %head)))
(defmacro try (& %forms)
  (let ((%body (filter (lambda (%f) (not (or (%clause? %f 'catch) (%clause? %f 'finally)))) %forms))
        (%catch (car (filter (%clause? _ 'catch) %forms)))
        (%finally (car (filter (%clause? _ 'finally) %forms)))
        (%guarded (if %catch
                      `(%try (lambda () ,@%body) (lambda (,(car (cdr %catch))) ,@(cdr (cdr %catch))))
                      `(do ,@%body))))
    (if %finally
        `(%unwind-protect (lambda () ,%guarded) (lambda () ,@(cdr %finally)))
        %guarded)))

; ---------- small functions ----------
(defun not (%x) (if %x nil t))
(defun list? (%x) (= (type %x) :list))      ; a non-empty list (nil is :nil)
(defun symbol? (%x) (= (type %x) :symbol))
(defun string? (%x) (= (type %x) :string))
(defun number? (%x) (contains? #{:int :float} (type %x)))
(defun vector? (%x) (= (type %x) :vector))
(defun set? (%x) (= (type %x) :set))
(defun map? (%x) (= (type %x) :map))
(defun fn? (%x) (= (type %x) :fn))
(defun atom? (%x) (not (list? %x)))
(defun list (& %xs) %xs)
(defun identity (%x) %x)

; (memoize f) is f with a cache from argument lists to results. f must be
; pure: a cached result is returned without calling f again. The cache lives
; in a box that only the returned function can see.
(defun memoize (%f)
  (let ((%cache (%box {})))
    (lambda (& %args)
      (let ((%seen (%unbox %cache)))
        (if (contains? %seen %args)
            (get %seen %args)
            (let ((%r (apply %f %args)))
              (%box-set! %cache (assoc (%unbox %cache) %args %r))
              %r))))))
(defun inc (%x) (+ %x 1))
(defun dec (%x) (- %x 1))
(defun abs (%x) (if (< %x 0) (- %x) %x))

; ---------- folds and sequences ----------
; range, map, filter and foldl are C primitives
(defun reverse (%xs) (foldl (lambda (%a %x) (cons %x %a)) nil %xs))
(defun foldr (%f %acc %xs)                  ; (f x1 (f x2 (f x3 acc)))
  (foldl (lambda (%a %x) (%f %x %a)) %acc (reverse %xs)))
(defun into (%to %from) (foldl conj %to %from))
(defun %any? (%p %xs) (foldl (lambda (%a %x) (or %a (%p %x))) nil %xs))

; ---------- collections ----------
(defun vector (& %xs) (into [] %xs))
(defun hash-set (& %xs) (into #{} %xs))
(defun hash-map (& %kvs)
  (loop ((%m {}) (%r %kvs))
    (cond ((= %r nil) %m)
          ((= (cdr %r) nil) (error "hash-map: needs an even number of keys and values"))
          (else (recur (assoc %m (car %r) (car (cdr %r))) (cdr (cdr %r)))))))
(defun keys (%m) (map (lambda ([%k _]) %k) %m))
(defun vals (%m) (map (lambda ([_ %v]) %v) %m))

; ---------- modules ----------
; (import clause ...) with clauses
;   m                          load module m; its names are m/name
;   (m al)                     ... and also bind al/name for each name
;   (a (b c) ... :from m)      bind a to m/a and c to m/b
;   (* :from m)                bind every name m defines
; Module m is a built-in module (lib/m.tl, compiled in), or else the file m.tl
; (geo.shapes is geo/shapes.tl) in the script's directory, the current
; directory, or a directory on $TAU_PATH. It is loaded once. Its top-level names (def, defun, defmacro) are stored as m/name:
; every use of them in the module's code, except in quoted data, is renamed
; before the code runs. So helpers stay private to the module, and macro
; templates refer to the module's own functions wherever they expand. Imports
; inside a module bind m-qualified names and run before the module's other forms.
; module name -> set of its names, in a box: the registry is the loader's one
; piece of state, and loading a module adds to it
(def %modules (%box {}))
(def %core-names #{})                       ; core names; set by %rebase-core

(defun %qualify (%prefix %s) (if %prefix (symbol (str %prefix "/" %s)) %s))
(defun %import-form? (%f) (%clause? %f 'import))
(defun %def-name (%f)                       ; the name a top-level form defines, or nil
  (match %f
    ((%head %name & _) :when (and (contains? #{'def 'defun 'defmacro} %head)
                                  (symbol? %name)) %name)
    (_ nil)))

(defun %rename (%x %names %prefix)          ; qualify uses of the module's names in code
  (let ((%y (match (type %x)
              (:symbol (cond ((contains? %names %x) (%qualify %prefix %x))
                             ((contains? %core-names %x) (%qualify 'core %x))
                             (else %x)))
              (:list (cond ((= (car %x) 'quote) %x)
                           ; import clauses name modules and imported names, not code
                           ((= (car %x) 'import) (cons (%rename (car %x) %names %prefix) (cdr %x)))
                           (else (cons (%rename (car %x) %names %prefix)
                                       (%rename (cdr %x) %names %prefix)))))
              (:vector (map (%rename _ %names %prefix) %x))
              (:set (map (%rename _ %names %prefix) %x))
              (:map (map (lambda ([%k %v]) [(%rename %k %names %prefix) (%rename %v %names %prefix)])
                         %x :type :map))
              (_ %x))))
    (if (= %y %x) %x %y)))                  ; keep the original: it may be a shared literal

; ((source . target) ...) for one import clause, after loading its module
(defun %import-pairs (%clause)
  (match %clause
    (%m :when (symbol? %m) (do (%load-module %m) nil))
    ((%m %al) :when (and (symbol? %m) (symbol? %al) (not (= %al :from)))
     (map (lambda (%n) (cons (%qualify %m %n) (%qualify %al %n))) (seq (%load-module %m))))
    (('* :from %m) (map (lambda (%n) (cons (%qualify %m %n) %n)) (seq (%load-module %m))))
    ((& %items) :when (contains? (into #{} %items) :from)
     (let (((%m & %syms) (reverse %items))
           (%defs (%load-module %m)))
       (unless (= (car %syms) :from) (error "import: expected (names ... :from module), got " %clause))
       (map (lambda (%s)
              (let (((%src %dst) (match %s ((%a %b) (list %a %b)) (%a (list %a %a)))))
                (unless (contains? %defs %src) (error "import: " %m " does not define " %src))
                (cons (%qualify %m %src) %dst)))
            (reverse (cdr %syms)))))
    (_ (error "import: bad clause " %clause))))

; bind the names imported by a list of clauses (qualified by %prefix inside a
; module); returns the set of target names
(defun %do-import (%clauses %prefix)
  (foldl (lambda (%acc %p)
           (eval (list 'def (%qualify %prefix (cdr %p)) (list 'quote (eval (car %p)))))
           (conj %acc (cdr %p)))
         #{} (foldl (lambda (%ps %c) (into %ps (%import-pairs %c))) nil %clauses)))
(defmacro import (& clauses) `(%do-import ',clauses nil))

(defun %load-module (%m)                    ; the set of names module %m defines
  (if (contains? (%unbox %modules) %m)
      (get (%unbox %modules) %m)
      (let ((%forms (or (%builtin-module (str %m))
                        (let ((%path (%find-module (str %m))))
                          (unless %path (error "import: cannot find module " %m))
                          (read-file %path))))
            (%defs (filter identity (map %def-name %forms) :type :set)))
        (%box-set! %modules (assoc (%unbox %modules) %m %defs)) ; registered first, so cycles stop
        (let ((%names (foldl (lambda (%ns %f)
                               (if (%import-form? %f) (into %ns (%do-import (cdr %f) %m)) %ns))
                             %defs %forms)))
          (foldl (lambda (%r %f) (if (%import-form? %f) %r (eval (%rename %f %names %m))))
                 nil %forms)
          %defs))))

; ---------- the core library as a module ----------
; The interpreter calls this once, after loading this file. Every global name
; that exists now (the C primitives and this file's definitions) becomes
; core/name, this file is evaluated again with its references renamed to
; core/..., and modules are renamed the same way. So user code that redefines
; map, say, changes its own `map` but not the one the library and modules use.
(defun %rebase-core ()
  (let ((%names (into #{} (%globals))))
    (foldl (lambda (%r %n) (eval (list 'def (%qualify 'core %n) (list 'quote (eval %n))))) nil %names)
    (foldl (lambda (%r %f) (eval (%rename %f %names 'core))) nil %core-forms)
    (foldl (lambda (%r %n) (eval (list 'def %n (list 'quote (eval (%qualify 'core %n)))))) nil %names)
    (def core/%core-names %names)))          ; read by the renamed module loader
