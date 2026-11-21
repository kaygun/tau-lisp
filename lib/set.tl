; set: set algebra and combinatorial constructions on sets.
;   (import set)  or  (import (union intersection :from set))
;
; Arguments may be any collections; results are sets. (Sets themselves are
; the core literal #{...}, built with hash-set or (into #{} coll).)

(import (every? :from seq))

(defun %as-set (c) (if (set? c) c (into #{} c)))

(defun union (& cs) (foldl (lambda (acc c) (into acc c)) #{} cs))

; Walk the smaller set and keep what the larger one contains.
(defun %intersect (a b)
  (let ((a (%as-set a)) (b (%as-set b)))
    (if (> (count a) (count b))
        (%intersect b a)
        (filter (lambda (x) (contains? b x)) a))))
(defun intersection (c & cs) (foldl %intersect (%as-set c) cs))

(defun difference (c & cs) (foldl (lambda (acc d) (foldl disj acc d)) (%as-set c) cs))
(defun symmetric-difference (a b)
  (union (difference a b) (difference b a)))

(defun subset? (a b) (let ((b (%as-set b))) (every? (lambda (x) (contains? b x)) a)))
(defun superset? (a b) (subset? b a))
(defun disjoint? (a b) (= (count (%intersect a b)) 0))

; ---------- constructions ----------
(defun power-set (c)                           ; the set of all subsets
  (foldl (lambda (ps x) (into ps (map (lambda (s) (conj s x)) ps))) #{#{}} (%as-set c)))

(defun subsets (c k)                           ; the subsets with k elements
  (loop ((xs (seq (%as-set c))) (k k) (prefix #{}) (out #{}) (stack nil))
    (cond ((= k 0)
           (let ((out (conj out prefix)))
             (match stack
               (nil out)
               (([xs k prefix] & stack) (recur xs k prefix out stack)))))
          ((= xs nil)
           (match stack
             (nil out)
             (([xs k prefix] & stack) (recur xs k prefix out stack))))
          (else
           ; take (car xs) now; come back later to skip it
           (recur (cdr xs) (dec k) (conj prefix (car xs)) out
                  (cons [(cdr xs) k prefix] stack))))))

(defun product (& cs)                          ; the set of vectors [x1 x2 ...]
  (foldl (lambda (tuples c)
           (foldl (lambda (out tuple) (into out (map (lambda (x) (conj tuple x)) (seq c))))
                  #{} tuples))
         #{[]} cs))

(defun partition-by (f c)                      ; a map from (f x) to the set of such x
  (foldl (lambda (m x) (assoc m (f x) (conj (get m (f x) #{}) x))) {} c))
