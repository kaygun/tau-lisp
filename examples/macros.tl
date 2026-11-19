; Macros and holes. The core library already provides `when`, `unless`, and
; the hole-based threading macro `->`; this file shows them and defines more.

; holes: (f a _) is a function of the missing argument, with f and a captured now
(def k 10)
(println (map (+ k _) [1 2 3]) (filter (< 2 _) '(1 2 3 4)) ((- _ _) 10 3))

; -> threads a value through forms; each hole receives the previous value
(println (-> 5 (+ 1 _) (* 2 _) (- 100 _)))
; each hole is a separate parameter, so (* _ _) takes two arguments; and a hole
; belongs to the call it appears in, so (= 0 (mod _ 2)) would compare 0 with a
; function. Use a lambda when an argument is used twice or in a nested call.
(println (-> (range 10) (filter (lambda (n) (= 0 (mod n 2))) _) (map (lambda (n) (* n n)) _) (foldl + 0 _)))

; a macro of our own: (record name field ...) defines a constructor returning a
; map from field names to values; the template map gets 'field keys
(defmacro record (name & fields)
  `(defun ,name ,fields
     ,(foldl (lambda (m f) (assoc m (list 'quote f) f)) {} fields)))

(record point x y)
(println (point 3 4))
(println (-> (point 3 4) (assoc _ 'z 5) (dissoc _ 'x)))

; (swap-args f) is a macro that builds a call with the last two arguments swapped
(defmacro swap-args (call) (let (((f & args) call)) `(,f ,@(reverse args))))
(println (swap-args (- 1 10)) (when nil :ran) (unless nil :ran))
