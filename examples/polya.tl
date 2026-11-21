; Polya counting for necklaces and bracelets. A necklace is a ring of n beads
; in k colours, counted up to rotation; a bracelet may also be turned over.
; Burnside's lemma: the number of colourings up to symmetry is the average,
; over the group, of k^(number of cycles of the group element).
(import (sum sort frequencies concat every? mapcat :from seq))

; Permutations of 0..n-1 are vectors: (p i) is where bead i goes.
(defun rotation (n r) (into [] (map (lambda (i) (mod (+ i r) n)) (range n))))
(defun reflection (n r) (into [] (map (lambda (i) (mod (+ n (- r i)) n)) (range n))))

(defun cyclic-group (n) (map (rotation n _) (range n)))
(defun dihedral-group (n)
  (concat (cyclic-group n) (map (reflection n _) (range n))))

; The cycle lengths of a permutation, e.g. [1 2 2] for a reflection of 5 beads.
(defun cycle-type (perm)
  (loop ((i 0) (seen #{}) (lengths []))
    (cond ((= i (count perm)) lengths)
          ((contains? seen i) (recur (inc i) seen lengths))
          (else
           (let ((cycle (loop ((j i) (cycle #{}))
                          (if (contains? cycle j) cycle (recur (perm j) (conj cycle j))))))
             (recur (inc i) (into seen cycle) (conj lengths (count cycle))))))))

; The cycle index as a map from sorted cycle types to how often they occur.
(defun cycle-index (group) (frequencies (map (lambda (p) (sort (cycle-type p))) group)))

(defun colourings (group k)
  (/ (sum (map (lambda (p) (pow k (count (cycle-type p)))) group))
     (count group)))

; The closed formula for necklaces, (1/n) sum_{d|n} phi(d) k^(n/d), as a check.
(defun gcd (a b) (if (= b 0) a (recur b (mod a b))))
(defun phi (n) (count (filter (lambda (i) (= (gcd i n) 1)) (range 1 (inc n)))))
(defun necklace-formula (n k)
  (/ (sum (map (lambda (d) (* (phi d) (pow k (quot n d))))
               (filter (lambda (d) (= (mod n d) 0)) (range 1 (inc n)))))
     n))

(println "cycle index of D6:" (cycle-index (dihedral-group 6)))
(println "2-colour necklaces, n = 1..12:" (map (lambda (n) (colourings (cyclic-group n) 2)) (range 1 13)))
(println "2-colour bracelets, n = 1..12:" (map (lambda (n) (colourings (dihedral-group n) 2)) (range 1 13)))
(println "3-colour necklaces, n = 1..8: " (map (lambda (n) (colourings (cyclic-group n) 3)) (range 1 9)))
(println "formula agrees:"
         (every? (lambda ([n k]) (= (colourings (cyclic-group n) k) (necklace-formula n k)))
                 (mapcat (lambda (n) (map (lambda (k) [n k]) (range 1 5))) (range 1 13))))
