; tau-lisp core library, compiled into the interpreter and loaded at startup.
;
; Calls run in the caller's environment, so a function passed to a library
; function can see that function's local variables. Two rules keep that safe:
;   1. Every local name in this file starts with `%`; user code should not use
;      `%` names. (The `%1 %2 ...` parameters of hole functions are the same.)
;   2. Library functions call their callbacks directly, or through the C
;      primitives map, filter, foldl and apply, which add no bindings. They
;      never hand a lambda that uses their own locals to another library
;      function, whose `%` locals could shadow them.

; ---------- definitions ----------
(def defmacro (macro defmacro (name params & body)
  `(def ,name (macro ,name ,params ,@body))))
(defmacro defun (name params & body)
  `(def ,name (lambda ,name ,params ,@body)))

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

; ---------- small functions ----------
(defun not (%x) (if %x nil t))
(defun atom? (%x) (not (= (type %x) :list)))
(defun list (& %xs) %xs)
(defun identity (%x) %x)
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
; Module m is the file m.tl (geo.shapes is geo/shapes.tl) in the script's
; directory, the current directory, or a directory on $TAU_PATH, and is loaded
; once. Its top-level names (def, defun, defmacro, closure) are stored as m/name:
; every use of them in the module's code, except in quoted data, is renamed
; before the code runs. So helpers stay private to the module, and macro
; templates refer to the module's own functions wherever they expand. Imports
; inside a module bind m-qualified names and run before the module's other forms.
(def %modules {})                           ; module name -> set of its names

(defun %qualify (%prefix %s) (if %prefix (symbol (str %prefix "/" %s)) %s))
(defun %import-form? (%f) (and (= (type %f) :list) (= (car %f) 'import)))
(defun %def-name (%f)                       ; the name a top-level form defines, or nil
  (match %f
    ((%head %name & _) :when (and (contains? #{'def 'defun 'defmacro 'closure} %head)
                                  (= (type %name) :symbol)) %name)
    (_ nil)))

(defun %rename (%x %names %prefix)          ; qualify uses of the module's names in code
  (let ((%y (match (type %x)
              (:symbol (if (contains? %names %x) (%qualify %prefix %x) %x))
              (:list (if (= (car %x) 'quote)
                         %x
                         (cons (%rename (car %x) %names %prefix) (%rename (cdr %x) %names %prefix))))
              (:vector (map (%rename _ %names %prefix) %x))
              (:set (map (%rename _ %names %prefix) %x))
              (:map (into {} (map (lambda ([%k %v]) [(%rename %k %names %prefix)
                                                     (%rename %v %names %prefix)]) %x)))
              (_ %x))))
    (if (= %y %x) %x %y)))                  ; keep the original: it may be a shared literal

; ((source . target) ...) for one import clause, after loading its module
(defun %import-pairs (%clause)
  (match %clause
    (%m :when (= (type %m) :symbol) (do (%load-module %m) nil))
    ((%m %al) :when (and (= (type %m) :symbol) (= (type %al) :symbol) (not (= %al :from)))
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
  (if (contains? %modules %m)
      (get %modules %m)
      (let ((%path (%find-module (str %m))))
        (unless %path (error "import: cannot find module " %m))
        (let ((%forms (read-file %path))
              (%defs (into #{} (filter identity (map %def-name %forms)))))
          (def %modules (assoc %modules %m %defs)) ; registered first, so cycles stop
          (let ((%names (foldl (lambda (%ns %f)
                                 (if (%import-form? %f) (into %ns (%do-import (cdr %f) %m)) %ns))
                               %defs %forms)))
            (foldl (lambda (%r %f) (if (%import-form? %f) %r (eval (%rename %f %names %m))))
                   nil %forms)
            %defs)))))
