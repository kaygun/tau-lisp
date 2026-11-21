; Partition numbers p(n) from Euler's pentagonal number theorem:
;   p(n) = sum_{k>=1} (-1)^(k+1) [p(n - k(3k-1)/2) + p(n - k(3k+1)/2)]
; with p(0) = 1 and p(m) = 0 for m < 0. The table of earlier values is
; threaded through loop as a vector: (ps m) holds p(m).
(import (take every? :from seq) (odd? :from math))

(defun p-at (ps m) (if (< m 0) 0 (ps m)))

(defun next-p (ps)
  (let ((n (count ps)))
    (loop ((k 1) (total 0))
      (let ((g1 (quot (* k (- (* 3 k) 1)) 2))
            (g2 (quot (* k (+ (* 3 k) 1)) 2)))
        (if (> g1 n)
            total
            (recur (inc k)
                   (+ total (* (if (odd? k) 1 -1)
                               (+ (p-at ps (- n g1)) (p-at ps (- n g2)))))))))))

(defun partition-table (n)
  (loop ((ps [1]))
    (if (> (count ps) n) ps (recur (conj ps (next-p ps))))))

; An independent check: the number of partitions of n into parts of size at
; most m, by the recurrence q(n, m) = q(n, m-1) + q(n-m, m).
(defun partitions-bounded (n m)
  (cond ((= n 0) 1)
        ((or (< n 0) (= m 0)) 0)
        (else (+ (partitions-bounded n (dec m)) (partitions-bounded (- n m) m)))))

(def ps (partition-table 1000))
(println "p(0..20):" (take 21 ps))
(println "p(100) =" (ps 100))
(println "p(200) =" (ps 200))
(println "p(1000) =" (ps 1000))          ; p(n) needs more than 64 bits from n = 406 on
(println "recurrences agree for n <= 30:"
         (= (take 31 ps) (map (lambda (n) (partitions-bounded n n)) (range 31) :type :vector)))
(println "Ramanujan: 5 divides p(5k+4) for 5k+4 <= 1000:"
         (every? (lambda (n) (= (mod (ps n) 5) 0)) (range 4 1001 5)))
