; Count points on y^2 = x^3 + ax + b over the finite field F_p.
; The formula assumes p is an odd prime. It returns nil when the
; discriminant is zero modulo p (the curve is singular).

(defun mod-exp-acc (base exponent modulus acc)
  (cond ((= exponent 0) acc)
        ((= (mod exponent 2) 0)
         (mod-exp-acc (mod (* base base) modulus)
                      (quot exponent 2) modulus acc))
        (else
         (mod-exp-acc (mod (* base base) modulus)
                      (quot (- exponent 1) 2) modulus
                      (mod (* acc base) modulus)))))

(defun mod-exp (base exponent modulus)
  (mod-exp-acc base exponent modulus 1))

(defun legendre (value p)
  (let ((residue (mod value p)))
    (cond ((= residue 0) 0)
          ((= (mod-exp residue (quot (- p 1) 2) p) 1) 1)
          (else -1))))

(defun count-points (a b p)
  (if (= (mod (+ (* 4 a a a) (* 27 b b)) p) 0)
      nil
      (+ 1 p
         (foldl (lambda (sum i)
                  (+ sum (legendre (+ (* i i i) (* a i) b) p)))
                0 (range p)))))

(println (mod-exp 3 255 32933))
(println (legendre 255 32933))
(println (count-points 7 13 32933))
