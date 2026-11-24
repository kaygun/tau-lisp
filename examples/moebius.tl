; Moebius function via the additive recursion
;   mu(1) = 1,   mu(n) = 1 - sum_{q=1}^{n-1} floor(n/q) * mu(q)
; which follows from sum_{m<=n} sum_{q|m} mu(q) = 1.
; The table of earlier values is threaded through as a vector:
; (mus k) holds mu(k+1).
(import seq (sum :from seq))

(defun next-mu (mus)
  (let ((n (inc (count mus))))
    (- 1 (sum (map (lambda (q) (* (quot n q) (mus (dec q)))) (range 1 n))))))

(defun moebius-table (n)
  (loop ((mus [1]))
    (if (>= (count mus) n) mus (recur (conj mus (next-mu mus))))))

(def mus (moebius-table 3000))
(println "mu(1..3000):" (seq/take 3000 mus))
(println "Mertens M(1000):" (sum mus))
