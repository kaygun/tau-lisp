; Count Latin squares by backtracking. A Latin square of order n is an n x n
; grid in which each of 0..n-1 appears once in every row and every column. It
; is reduced when its first row and first column are 0 1 ... n-1. Every Latin
; square comes from a reduced one by permuting all columns and the rows after
; the first, so L(n) = n! (n-1)! R(n).

(defun factorial (n) (foldl * 1 (range 1 (inc n))))

; Fill cells left to right, top to bottom. rows and cols are vectors of the
; sets of symbols already used in each row and column; counting needs nothing
; else about the grid.
(defun fill (n r c rows cols)
  (cond ((= r n) 1)
        ((= c n) (fill n (inc r) 1 rows cols))
        (else
         (foldl (lambda (total s)
                  (if (or (contains? (rows r) s) (contains? (cols c) s))
                      total
                      (+ total (fill n r (inc c)
                                     (assoc rows r (conj (rows r) s))
                                     (assoc cols c (conj (cols c) s))))))
                0 (range n)))))

; The first row and column are fixed, so row i and column i start with {i},
; and filling starts at row 1, column 1.
(defun reduced-count (n)
  (let ((start (into [] (map (lambda (i) #{i}) (range n)))))
    (fill n 1 1 start start)))

(def reduced (map reduced-count (range 1 7)))
(println "reduced squares R(1..6):" reduced)
(println "all squares    L(1..6):"
         (map (lambda (n r) (* (factorial n) (factorial (dec n)) r)) (range 1 7) reduced))
