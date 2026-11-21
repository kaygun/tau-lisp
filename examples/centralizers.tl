; Count isomorphism classes of simple graphs using Burnside's lemma, grouping
; permutations by cycle shape. A permutation's centralizer determines how many
; permutations have that shape; its action on K_n's edges determines the
; number of fixed graphs.
(import (concat mapcat frequencies :from seq))

(defun difference (a b) (foldl disj a b))

(defun factorial (n)
  (foldl * 1 (range 1 (inc n))))

; Nonincreasing integer partitions of n with exactly k parts.
(defun partitions-fixed (n k)
  (cond ((< n k) nil)
        ((= k 1) (list [n]))
        ((= n k) (list (into [] (map (lambda (_) 1) (range n)))))
        (else
         (concat (map (lambda (part) (conj part 1))
                      (partitions-fixed (dec n) (dec k)))
                 (map (lambda (part) (map inc part))
                      (partitions-fixed (- n k) k))))))

(defun integer-partitions (n)
  (mapcat (lambda (k) (partitions-fixed n k)) (range 1 (inc n))))

; Return the canonical one-line permutation for a cycle partition.
(defun cycle-values (size shift)
  (conj (into [] (range (inc shift) (+ shift size))) shift))

(defun permutation-from-parts (parts)
  (loop ((remaining (seq parts)) (shift 1) (perm []))
    (if (= remaining nil)
        perm
        (let ((size (car remaining)))
          (recur (cdr remaining) (+ shift size)
                 (into perm (cycle-values size shift)))))))

; Product over cycle lengths m of (multiplicity(m)! * m^multiplicity(m)),
; the denominator in the count of permutations with this cycle shape.
(defun centralizer-size (parts)
  (foldl (lambda (product [length multiplicity])
           (* product (factorial multiplicity) (pow length multiplicity)))
         1 (frequencies parts)))

(defun number-of-permutations (parts)
  (/ (factorial (foldl + 0 parts)) (centralizer-size parts)))

(defun complete-graph-edges (n)
  (foldl (lambda (edges i)
           (foldl (lambda (edges j) (conj edges [i j]))
                  edges (range (inc i) (inc n))))
         #{} (range 1 n)))

(defun permute-edge (perm edge)
  (let ((a (get perm (dec (get edge 0))))
        (b (get perm (dec (get edge 1)))))
    (if (< a b) [a b] [b a])))

; The orbit of one edge under the permutation action.
(defun edge-orbit (perm edge)
  (loop ((seen #{}) (current edge))
    (if (contains? seen current)
        seen
        (recur (conj seen current) (permute-edge perm current)))))

(defun number-of-edge-orbits (perm edges)
  (loop ((remaining edges) (orbits 0))
    (if (= remaining #{})
        orbits
        (let ((orbit (edge-orbit perm (car (seq remaining)))))
          (recur (difference remaining orbit) (inc orbits))))))

(defun experiment (n)
  (let ((edges (complete-graph-edges n)))
    (/ (foldl (lambda (total parts)
                (let ((perm (permutation-from-parts parts)))
                  (+ total (* (number-of-permutations parts)
                              (pow 2 (number-of-edge-orbits perm edges))))))
              0 (integer-partitions n))
       (factorial n))))

(println (map experiment (range 1 11)))
