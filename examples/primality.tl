; Primality testing: trial division, the Fermat test, and Miller-Rabin.
; math/mod-mul and math/mod-exp work for integers of any size. With twelve
; bases the test is exact below 3.3e24. (math/prime? is the library's version.)
(import math random (every? any? find-first take :from seq)
        (mod-exp mod-mul even? odd? prime-factors :from math))

(defun prime-by-division? (n)
  (and (> n 1)
       (loop ((d 2))
         (cond ((> (* d d) n) t)
               ((= (mod n d) 0) nil)
               (else (recur (inc d)))))))

; Fermat: a prime n satisfies a^(n-1) = 1 mod n for every a not divisible by n.
(defun fermat-witness? (a n) (not (= (mod-exp a (dec n) n) 1)))

; Miller-Rabin: write n - 1 = 2^s d with d odd. A prime n has a^d = 1, or
; a^(2^r d) = -1 for some r < s. A base that fails both proves n composite.
(defun split-twos (m)
  (loop ((s 0) (d m))
    (if (even? d) (recur (inc s) (quot d 2)) [s d])))

(defun mr-witness? (a n)
  (let (([s d] (split-twos (dec n)))
        (x (mod-exp a d n)))
    (and (not (= x 1))
         (loop ((r 0) (x x))
           (cond ((= x (dec n)) nil)
                 ((= r (dec s)) t)
                 (else (recur (inc r) (mod-mul x x n))))))))

; With the first twelve primes as bases the test is exact for n < 3.3e24.
(def bases [2 3 5 7 11 13 17 19 23 29 31 37])
(defun prime? (n)
  (cond ((< n 2) nil)
        ((contains? (into #{} bases) n) t)
        ((any? (lambda (p) (= (mod n p) 0)) bases) nil)
        (else (not (any? (mr-witness? _ n) bases)))))

; The probabilistic form: each random base catches a composite with
; probability at least 3/4.
(defun probably-prime? (n rounds)
  (or (contains? #{2 3} n)
      (and (> n 3) (odd? n)
           (not (any? (lambda (_) (mr-witness? (+ 2 (random/random-int (math/min (- n 3) 2147483647))) n))
                      (range rounds))))))

(println "agrees with trial division below 20000:"
         (every? (lambda (n) (= (prime? n) (prime-by-division? n))) (range 20000)))

; Carmichael numbers are composite but fool the Fermat test for every base
; coprime to them. By Korselt's criterion they are the composite, squarefree
; n with p - 1 dividing n - 1 for every prime p dividing n.
(defun carmichael? (n)
  (let ((ps (prime-factors n)))
    (and (> (count ps) 1)
         (= (count (into #{} ps)) (count ps))
         (every? (lambda (p) (= (mod (dec n) (dec p)) 0)) ps))))
(def carmichaels (filter carmichael? (range 3 10000 2)))
(println "Carmichael numbers below 10000:" carmichaels)
(println "Fermat base 2 passes them all:"
         (every? (lambda (n) (not (fermat-witness? 2 n))) carmichaels))
(println "Miller-Rabin rejects them all:" (every? (lambda (n) (not (prime? n))) carmichaels))
(println "the first base that is a Miller-Rabin witness for 561:"
         (find-first (mr-witness? _ 561) (range 2 561)))

(random/seed! 7)
(println "random-base test agrees below 5000:"
         (every? (lambda (n) (= (probably-prime? n 10) (prime-by-division? n))) (range 5000)))
(println "the 5 primes after 2^31:"
         (take 5 (filter prime? (range 2147483648 2147484000))))
(println "2147483647 = 2^31 - 1 is prime:" (prime? 2147483647))
(println "3215031751 fools bases 2, 3, 5, 7 but not twelve:"
         (not (any? (mr-witness? _ 3215031751) [2 3 5 7])) (prime? 3215031751))
(println "the largest prime below 2^63:"
         (find-first prime? (range 9223372036854775807 9223372036854775000 -1)))
; Integers have no size limit, so the test runs on Mersenne numbers too.
(println "Mersenne primes 2^p - 1 for p <= 127: p ="
         (filter (lambda (p) (prime? (- (pow 2 p) 1))) (range 2 128)))
