; Moebius function via the additive recursion
;   mu(1) = 1,   mu(n) = 1 - sum_{q=1}^{n-1} floor(n/q) * mu(q)
; which follows from sum_{m<=n} sum_{q|m} mu(q) = 1.
; The table of earlier values is threaded through as a vector:
; (mus k) holds mu(k+1).

(defun next-mu (mus)
  (let ((n (+ (count mus) 1)))
    (- 1 (foldl (lambda (acc q) (+ acc (* (quot n q) (mus (- q 1)))))
                0 (range 1 n)))))

(defun moebius-table (n)
  (loop ((mus [1]))
    (if (>= (count mus) n) mus (recur (conj mus (next-mu mus))))))

(println (moebius-table 3000))
