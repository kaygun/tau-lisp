; Primality testing: trial division, the Fermat test, and Miller-Rabin.
; Products are reduced mod n after every step, so n must stay below 2^31.5
; (about 3.03e9) for n^2 to fit in a 64-bit integer.
(import random (every? any? find-first take :from seq))

(defun mod-exp (b e n)
  (loop ((b (mod b n)) (e e) (acc 1))
    (cond ((= e 0) acc)
          ((= (mod e 2) 0) (recur (mod (* b b) n) (quot e 2) acc))
          (else (recur (mod (* b b) n) (quot e 2) (mod (* acc b) n))))))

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
    (if (= (mod d 2) 0) (recur (inc s) (quot d 2)) [s d])))

(defun mr-witness? (a n)
  (let (([s d] (split-twos (dec n)))
        (x (mod-exp a d n)))
    (and (not (= x 1))
         (loop ((r 0) (x x))
           (cond ((= x (dec n)) nil)
                 ((= r (dec s)) t)
                 (else (recur (inc r) (mod (* x x) n))))))))

; With bases 2, 3, 5 and 7 the test is exact for n < 3,215,031,751.
(defun prime? (n)
  (cond ((< n 2) nil)
        ((contains? #{2 3 5 7} n) t)
        ((= (mod n 2) 0) nil)
        (else (not (any? (mr-witness? _ n) [2 3 5 7])))))

; The probabilistic form: each random base catches a composite with
; probability at least 3/4.
(defun probably-prime? (n rounds)
  (or (contains? #{2 3} n)
      (and (> n 3) (= (mod n 2) 1)
           (not (any? (lambda (_) (mr-witness? (+ 2 (random/random-int (- n 3))) n))
                      (range rounds))))))

(println "agrees with trial division below 20000:"
         (every? (lambda (n) (= (prime? n) (prime-by-division? n))) (range 20000)))

; Carmichael numbers are composite but fool the Fermat test for every base
; coprime to them. By Korselt's criterion they are the composite, squarefree
; n with p - 1 dividing n - 1 for every prime p dividing n.
(defun prime-factors (n)
  (loop ((n n) (d 2) (ps []))
    (cond ((= n 1) ps)
          ((> (* d d) n) (conj ps n))
          ((= (mod n d) 0) (recur (quot n d) d (conj ps d)))
          (else (recur n (inc d) ps)))))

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
