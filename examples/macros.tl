; Macros: syntax built from quasiquote, including vector and map templates.

(defmacro unless (c & body) `(if ,c nil (do ,@body)))
(defmacro when (c & body) `(if ,c (do ,@body) nil))

; (-> x (f a) (g b)) threads x through as the first argument
(defmacro -> (x & forms)
  (foldl (lambda (acc f)
           (match f
             ((head & args) `(,head ,acc ,@args))
             (sym `(,sym ,acc))))
         x forms))

; (record name field ...) defines a constructor returning a map from
; field names to values; the template map gets 'field keys and field values
(defmacro record (name & fields)
  `(defun ,name ,fields
     ,(foldl (lambda (m f) (assoc m (list 'quote f) f)) {} fields)))

(println (unless nil :ran) (when nil :ran))
(println (-> 5 (+ 1) (* 2) (- 3)))
(record point x y)
(println (point 3 4))
(println (-> (point 3 4) (assoc 'z 5) (dissoc 'x)))
