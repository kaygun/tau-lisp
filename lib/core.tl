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
