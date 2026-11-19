; Symbolic differentiation and simplification with pattern matching.
; Expressions are quoted lists: (+ a b), (* a b), (^ a n), numbers, symbols.

(defun simplify (e)
  (match e
    (('+ 0 x) (simplify x))
    (('+ x 0) (simplify x))
    (('* 0 _) 0)
    (('* _ 0) 0)
    (('* 1 x) (simplify x))
    (('* x 1) (simplify x))
    (('^ x 1) (simplify x))
    (('^ _ 0) 1)
    ((op a b) :when (and (= (type a) :int) (= (type b) :int) (contains? #{'+ '*} op))
     (if (= op '+) (+ a b) (* a b)))
    ((op a b) (let ((a2 (simplify a)) (b2 (simplify b)))
                (if (and (= a a2) (= b b2)) e (simplify (list op a2 b2)))))
    (_ e)))

(defun d (e x)                      ; derivative of e with respect to x
  (match e
    (n :when (= (type n) :int) 0)
    (s :when (= (type s) :symbol) (if (= s x) 1 0))
    (('+ a b) `(+ ,(d a x) ,(d b x)))
    (('* a b) `(+ (* ,(d a x) ,b) (* ,a ,(d b x))))
    (('^ a n) `(* (* ,n (^ ,a ,(- n 1))) ,(d a x)))))

(def poly '(+ (* 3 (^ x 2)) (+ (* 2 x) 7)))
(print poly)
(print (simplify (d poly 'x)))
(print (simplify (d (simplify (d poly 'x)) 'x)))
(print (simplify '(* (+ 1 1) (+ x 0))))
