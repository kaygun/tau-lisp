; seq: functions on sequences (lists, vectors, sets, maps as [k v] entries).
;   (import seq)  or  (import (sort take group-by :from seq))
;
; Functions that pick out elements (take, drop, distinct, sort, ...) return a
; vector for a vector and a list otherwise. compare is in the core.

(defun %like (c xs) (if (vector? c) (into [] xs) xs)) ; xs, shaped like c
(defun %vec-slice (v lo hi)
  (let ((n (count v))
        (a (if (> lo 0) lo 0))
        (b (if (< hi n) hi n)))
    (loop ((i a) (acc [])) (if (>= i b) acc (recur (inc i) (conj acc (get v i)))))))
(defun %vec-prefix (p v)                                 ; length of leading prefix matching p
  (let ((n (count v)))
    (loop ((i 0)) (if (and (< i n) (p (get v i))) (recur (inc i)) i))))

; ---------- elements ----------
(defun first (c) (if (vector? c) (get c 0) (car (seq c))))
(defun second (c) (if (vector? c) (get c 1) (car (cdr (seq c)))))
(defun rest (c) (cdr (seq c)))                          ; a list
(defun last (c)
  (if (vector? c)
      (let ((n (count c))) (if (= n 0) nil (get c (dec n))))
      (foldl (lambda (_ x) x) nil c)))
(defun index-of (x c)                                    ; the position of x, or nil
  (if (vector? c)
      (let ((n (count c)))
        (loop ((i 0)) (cond ((= i n) nil) ((= (get c i) x) i) (else (recur (inc i))))))
      (loop ((s (seq c)) (i 0))
        (cond ((= s nil) nil) ((= (car s) x) i) (else (recur (cdr s) (inc i)))))))
(defun find-first (p c)                                  ; the first element where p holds
  (if (vector? c)
      (let ((n (count c)))
        (loop ((i 0))
          (if (= i n) nil (let ((x (get c i))) (if (p x) x (recur (inc i)))))))
      (loop ((s (seq c)))
        (cond ((= s nil) nil) ((p (car s)) (car s)) (else (recur (cdr s)))))))
(defun any? (p c)
  (if (vector? c)
      (let ((n (count c)))
        (loop ((i 0)) (cond ((= i n) nil) ((p (get c i)) t) (else (recur (inc i))))))
      (loop ((s (seq c))) (cond ((= s nil) nil) ((p (car s)) t) (else (recur (cdr s)))))))
(defun every? (p c) (not (any? (lambda (x) (not (p x))) c)))

; ---------- taking apart ----------
(defun take (n c)
  (if (vector? c)
      (%vec-slice c 0 n)
      (loop ((s (seq c)) (k n) (acc nil))
        (if (or (= s nil) (<= k 0)) (reverse acc) (recur (cdr s) (dec k) (cons (car s) acc))))))
(defun drop (n c)
  (if (vector? c)
      (%vec-slice c n (count c))
      (loop ((s (seq c)) (k n)) (if (or (= s nil) (<= k 0)) s (recur (cdr s) (dec k))))))
(defun take-while (p c)
  (if (vector? c)
      (%vec-slice c 0 (%vec-prefix p c))
      (loop ((s (seq c)) (acc nil))
        (if (and s (p (car s))) (recur (cdr s) (cons (car s) acc)) (reverse acc)))))
(defun drop-while (p c)
  (if (vector? c)
      (%vec-slice c (%vec-prefix p c) (count c))
      (loop ((s (seq c))) (if (and s (p (car s))) (recur (cdr s)) s))))
(defun partition-all (n c)                               ; chunks of n; the last may be shorter
  (when (<= n 0) (error "partition: size must be positive"))
  (loop ((s (seq c)) (acc nil))
    (if (= s nil)
        (reverse acc)
        (let (([chunk rest-s] (loop ((r s) (k n) (ch nil))
                                (if (or (= r nil) (= k 0))
                                    [(%like c (reverse ch)) r]
                                    (recur (cdr r) (dec k) (cons (car r) ch))))))
          (recur rest-s (cons chunk acc))))))
(defun partition (n c)                                   ; chunks of exactly n
  (filter (lambda (chunk) (= (count chunk) n)) (partition-all n c)))

; ---------- combining ----------
(defun concat (& cs) (foldr (lambda (c acc) (foldr cons acc c)) nil cs)) ; a list
(defun mapcat (f & cs) (apply concat (seq (apply map f cs))))
(defun %flatten-into (c acc)
  (foldr (lambda (x tail)
           (if (or (list? x) (vector? x)) (%flatten-into x tail) (cons x tail)))
         acc c))
(defun flatten (c) (%flatten-into c nil))            ; nested lists and vectors, as one list
(defun zip (& cs) (seq (apply map vector cs)))           ; a list of vectors
(defun repeat (n x)
  (loop ((k n) (acc nil)) (if (<= k 0) acc (recur (dec k) (cons x acc)))))

; ---------- selecting ----------
(defun remove (p c) (filter (lambda (x) (not (p x))) c))
(defun distinct (c)                                      ; first occurrences, in order
  (%like c (reverse (first (foldl (lambda ([acc seen] x)
                                   (if (contains? seen x) [acc seen] [(cons x acc) (conj seen x)]))
                                 [nil #{}] c)))))

; ---------- ordering ----------
; (sort c [less]): stable; less is a function of two values, true when the
; first goes before the second. The default order is compare's.
(defun sort (c & less) (%like c (apply %sort c less)))
(defun sort-by (key c & less)                            ; by (key x), computed once per element
  (let ((cmp (if less
                 (let ((before (car less))) (lambda ([ka _] [kb _]) (before ka kb)))
                 (lambda ([ka _] [kb _]) (< (compare ka kb) 0)))))
    (%like c (map second (%sort (map (lambda (x) [(key x) x]) c) cmp)))))

; ---------- summarizing ----------
(defun group-by (f c)                                    ; key -> vector of elements, in order
  (foldl (lambda (m x) (let ((k (f x))) (assoc m k (conj (get m k []) x)))) {} c))
(defun frequencies (c) (foldl (lambda (m x) (assoc m x (inc (get m x 0)))) {} c))
(defun sum (c) (foldl + 0 c))
(defun min (c) (foldl (lambda (a b) (if (< (compare b a) 0) b a)) (first c) (rest c)))
(defun max (c) (foldl (lambda (a b) (if (> (compare b a) 0) b a)) (first c) (rest c)))
