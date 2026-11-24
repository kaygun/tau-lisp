; math: integer and number-theory functions.
;   (import math)  or  (import (gcd binomial prime? :from math))
;
; Integers have no size limit. mod-mul, mod-exp and isqrt are C primitives
; with fast paths for 64-bit arguments and GMP for larger ones.

; ---------- predicates ----------
(defun zero? (n) (== n 0))
(defun pos? (n) (> n 0))
(defun neg? (n) (< n 0))
(defun even? (n) (= (mod n 2) 0))
(defun odd? (n) (= (mod n 2) 1))

; ---------- comparison ----------
(defun min (x & xs) (foldl (lambda (a b) (if (< b a) b a)) x xs)) ; numbers; seq/min takes a collection
(defun max (x & xs) (foldl (lambda (a b) (if (> b a) b a)) x xs))

; ---------- divisibility ----------
(defun gcd (& ns)
  (foldl (lambda (a b) (loop ((a (abs a)) (b (abs b))) (if (= b 0) a (recur b (mod a b)))))
         0 ns))
(defun lcm (& ns)
  (foldl (lambda (a b) (if (or (= a 0) (= b 0)) 0 (abs (* (quot a (gcd a b)) b)))) 1 ns))

; (ext-gcd a b) is [g x y] with g = gcd(a, b) = a x + b y.
(defun ext-gcd (a b)
  (loop ((r0 a) (r1 b) (x0 1) (x1 0) (y0 0) (y1 1))
    (if (= r1 0)
        (if (< r0 0) [(- r0) (- x0) (- y0)] [r0 x0 y0])
        (let ((q (quot r0 r1)))
          (recur r1 (- r0 (* q r1)) x1 (- x0 (* q x1)) y1 (- y0 (* q y1)))))))

; ---------- modular arithmetic ----------
(defun mod-mul (a b m) (%mod-mul a b m))
(defun mod-exp (b e m) (%mod-exp b e m))
(defun mod-inverse (a m)                       ; x with a x = 1 mod m, or nil
  (let (([g x _] (ext-gcd a m)))
    (if (= g 1) (mod x m) nil)))

; (crt [r1 m1] [r2 m2] ...) is [r m]: the x mod m = lcm(m1, ...) with
; x = ri mod mi for every i, or nil when the congruences are inconsistent.
(defun crt (& congruences)
  (foldl (lambda (acc [r2 m2])
           (when acc
             (let (([r1 m1] acc)
                   ([g p _] (ext-gcd m1 m2)))
               (when (= (mod (- r2 r1) g) 0)
                 ; x = r1 + m1 k, where m1 k = r2 - r1 mod m2
                 (let ((k (mod-mul (quot (- r2 r1) g) p (quot m2 g)))
                       (m (* (quot m1 g) m2)))
                   [(mod (+ r1 (* m1 k)) m) m])))))
         [0 1] congruences))

; ---------- counting ----------
(defun factorial (n) (foldl * 1 (range 2 (inc n))))
; n choose k. Each step computes acc (n-i) / (i+1) exactly; dividing out
; g = gcd(acc, i+1) first keeps every intermediate no larger than the result.
(defun binomial (n k)
  (if (or (< k 0) (> k n))
      0
      (let ((k (min k (- n k))))
        (foldl (lambda (acc i)
                 (let ((g (gcd acc (inc i))))
                   (* (quot acc g) (quot (- n i) (quot (inc i) g)))))
               1 (range k)))))

; ---------- integers ----------
(defun isqrt (n) (%isqrt n))                   ; the largest r with r * r <= n

; The prime factors of n > 0 in increasing order, with repetition.
(defun prime-factors (n)
  (loop ((n n) (d 2) (ps []))
    (cond ((= n 1) ps)
          ((> d (quot n d)) (conj ps n))
          ((= (mod n d) 0) (recur (quot n d) d (conj ps d)))
          (else (recur n (if (= d 2) 3 (+ d 2)) ps)))))

(defun divisors (n)                            ; the positive divisors of n > 0, sorted
  (let ((r (isqrt n))
        (small (filter (lambda (d) (= (mod n d) 0)) (range 1 (inc r)) :type :vector)))
    (foldr (lambda (d out) (if (= (* d d) n) out (conj out (quot n d)))) small small)))

(defun totient (n)
  (foldl (lambda (acc p) (* (quot acc p) (dec p))) n (into #{} (prime-factors n))))

; Miller-Rabin with the first twelve prime bases. This is exact for every n
; below 3.3e24; for larger n a composite passes with negligible probability.
(defun %witness? (a n s d)
  (let ((x (mod-exp a d n)))
    (and (not (= x 1))
         (loop ((r 0) (x x))
           (cond ((= x (dec n)) nil)
                 ((= r (dec s)) t)
                 (else (recur (inc r) (mod-mul x x n))))))))

(def %prime-bases [2 3 5 7 11 13 17 19 23 29 31 37])
(def %prime-base-set #{2 3 5 7 11 13 17 19 23 29 31 37})

(defun %any-base? (pred)
  (let ((n (count %prime-bases)))
    (loop ((i 0))
      (cond ((= i n) nil)
            ((pred (get %prime-bases i)) t)
            (else (recur (inc i)))))))

(defun prime? (n)
  (cond ((< n 2) nil)
        ((contains? %prime-base-set n) t)
        ((%any-base? (lambda (p) (= (mod n p) 0))) nil)
        (else
         (let (([s d] (loop ((s 0) (d (dec n)))
                        (if (even? d) (recur (inc s) (quot d 2)) [s d]))))
           (not (%any-base? (lambda (a) (%witness? a n s d))))))))
