; set: set algebra and combinatorial constructions on sets.
;   (import set)  or  (import (union intersection :from set))
;
; Arguments may be any collections; results are sets. (Sets themselves are
; the core literal #{...}, built with hash-set or (into #{} coll).)

(import (every? :from seq))

(defun %as-set (c) (if (set? c) c (into #{} c)))

(defun union (& cs) (foldl into #{} cs))

; Walk the smaller set and keep what the larger one contains.
(defun %intersect (a b)
  (let ((a (%as-set a)) (b (%as-set b)))
    (if (> (count a) (count b))
        (%intersect b a)
        (filter (lambda (x) (contains? b x)) a))))
(defun intersection (c & cs) (foldl %intersect (%as-set c) cs))

(defun difference (c & cs) (foldl (lambda (acc d) (foldl disj acc d)) (%as-set c) cs))
(defun symmetric-difference (a b)
  (let ((a (%as-set a)) (b (%as-set b)))
    (union (difference a b) (difference b a))))

(defun subset? (a b) (let ((b (%as-set b))) (every? (lambda (x) (contains? b x)) a)))
(defun superset? (a b) (subset? b a))
(defun disjoint? (a b)
  (let ((a (%as-set a)) (b (%as-set b)))
    (if (> (count a) (count b))
        (disjoint? b a)
        (every? (lambda (x) (not (contains? b x))) a))))

; ---------- constructions ----------
(defun power-set (c)                           ; the set of all subsets
  (foldl (lambda (ps x) (into ps (map (lambda (s) (conj s x)) ps))) #{#{}} (%as-set c)))

(defun subsets (c k)                           ; the subsets with k elements
  (let ((s (%as-set c)))
    (%subsets (seq s) k (count s))))
(defun %subsets (xs k n)                       ; n is the length of the list xs
  (cond ((= k 0) #{#{}})
        ((< n k) #{})
        (else (into (map (conj _ (car xs)) (%subsets (cdr xs) (dec k) (dec n)))   ; with (car xs)
                    (%subsets (cdr xs) k (dec n))))))                             ; without it

(defun product (& cs)                          ; the set of vectors [x1 x2 ...]
  (foldl (lambda (tuples c)
           (foldl (lambda (out tuple) (into out (map (lambda (x) (conj tuple x)) (seq c))))
                  #{} tuples))
         #{[]} cs))

(defun partition-by (f c)                      ; a map from (f x) to the set of such x
  (foldl (lambda (m x) (let ((k (f x))) (assoc m k (conj (get m k #{}) x)))) {} c))
