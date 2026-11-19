; Named closures: functions capture nothing; the closure a call runs in is
; chosen at the call site with with-closure.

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

; a plain call sees the caller's bindings instead
(defun quote-for (amount) (let ((region "US") (tax-rate 0)) (describe amount)))
(println (quote-for 100))

; a missing binding is an error, not a silent global lookup
(closure incomplete ((region "XX")))
(println "next line fails: tax-rate is not in the closure")
(with-closure incomplete (describe 1))
