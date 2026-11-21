; Count points on y^2 = x^3 + ax + b over the finite field F_p, including
; the point at infinity. The formula assumes p is an odd prime. It returns
; nil when the discriminant is zero modulo p (the curve is singular).

; base^exponent mod modulus, by repeated squaring.
(defun mod-exp (base exponent modulus)
  (loop ((b (mod base modulus)) (e exponent) (acc 1))
    (cond ((= e 0) acc)
          ((= (mod e 2) 0) (recur (mod (* b b) modulus) (quot e 2) acc))
          (else (recur (mod (* b b) modulus) (quot e 2) (mod (* acc b) modulus))))))

; The Legendre symbol (value/p), by Euler's criterion.
(defun legendre (value p)
  (let ((r (mod value p)))
    (cond ((= r 0) 0)
          ((= (mod-exp r (quot (- p 1) 2) p) 1) 1)
          (else -1))))

; Each x contributes 1 + (f(x)/p) points, plus one point at infinity.
(defun count-points (a b p)
  (unless (= (mod (+ (* 4 a a a) (* 27 b b)) p) 0)
    (foldl (lambda (total x) (+ total (legendre (+ (* x x x) (* a x) b) p)))
           (+ 1 p) (range p))))

(println (mod-exp 3 255 32933))
(println (legendre 255 32933))
(println (count-points 7 13 32933))
