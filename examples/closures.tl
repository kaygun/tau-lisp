; Named closures: a name a function leaves free is taken from the closure
; chosen at the call site with with-closure (and otherwise from the globals).

(defun price (amount) (/ (* amount (+ 100 tax-rate)) 100))   ; tax-rate (%) is free
(defun describe (amount) (str region ": " (price amount)))

(closure germany ((region "DE") (tax-rate 19)))
(closure japan   ((region "JP") (tax-rate 10)))

(println (with-closure germany (describe 100)))
(println (with-closure japan (describe 100)))

; one function, many environments
(println (map (lambda (c) (with-closure c (describe 50))) [germany japan]))

; derive a closure without changing the original
(def germany-reduced (extend-closure germany {:tax-rate 7}))
(println (with-closure germany-reduced (describe 100)))
(println (closure->map germany) (closure->map germany-reduced))

; scope is lexical: a caller's local variables are not seen by the functions
; it calls, but a function keeps the variables of the place it was made, and
; those win over the closure
(defun pricer (rate) (lambda (amount) (/ (* amount (+ 100 rate)) 100)))
(def us-price (pricer 0))
(println (us-price 100) (with-closure germany (us-price 100)))

; a missing binding is an error, not a silent global lookup
(closure incomplete ((region "XX")))
(println "missing binding:" (try (with-closure incomplete (describe 1))
                                  (catch e e)))
