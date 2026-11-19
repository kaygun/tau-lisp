; FizzBuzz three ways: cond, match on a vector of remainders, and loop/recur.

(defun fizz-cond (n)
  (cond ((= 0 (mod n 15)) "FizzBuzz")
        ((= 0 (mod n 3)) "Fizz")
        ((= 0 (mod n 5)) "Buzz")
        (else n)))

(defun fizz-match (n)
  (match [(mod n 3) (mod n 5)]
    ([0 0] "FizzBuzz")
    ([0 _] "Fizz")
    ([_ 0] "Buzz")
    (_ n)))

(println (map fizz-cond (range 1 16)))
(println (= (map fizz-cond (range 1 101)) (map fizz-match (range 1 101))))

; loop/recur collecting into a vector
(println (loop ((i 1) (out []))
           (if (> i 15) out (recur (+ i 1) (conj out (fizz-match i))))))
