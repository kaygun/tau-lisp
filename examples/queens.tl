; N-queens: count all solutions by backtracking over rows.
; A partial board is a vector of column indices, one per placed row.

(defun safe? (cols c)
  (let ((row (count cols)))
    (loop ((r 0))
      (cond ((= r row) t)
            ((let ((q (cols r)))
               (or (= q c) (= (abs (- q c)) (- row r)))) nil)
            (else (recur (+ r 1)))))))

(defun solutions (n cols)
  (if (= (count cols) n)
      1
      (foldl (lambda (acc c) (if (safe? cols c) (+ acc (solutions n (conj cols c))) acc))
             0 (range n))))

(println (map (lambda (n) [n (solutions n [])]) (range 1 9)))
