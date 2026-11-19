; Sets and maps: a prime sieve, set algebra, and a word-frequency table.
(import (frequencies sum :from seq))

; sieve: remove multiples of each prime from a set of candidates
(defun primes-below (n)
  (loop ((p 2) (left (foldl conj #{} (range 2 n))))
    (if (> (* p p) n)
        left
        (recur (+ p 1)
               (if (contains? left p)
                   (foldl disj left (range (* p p) n p))
                   left)))))

(def ps (primes-below 100))
(println (count ps) "primes below 100")
(println (sum ps))

(defun union (a b) (foldl conj a b))
(defun intersection (a b) (filter (lambda (x) (contains? b x)) a))
(defun difference (a b) (foldl disj a b))
(def odds (foldl conj #{} (range 1 30 2)))
(println (count (intersection ps odds)) (difference (intersection ps (foldl conj #{} (range 30))) odds))
(println (= (union #{1 2} #{2 3}) #{3 2 1}))

; use the standard sequence helper to build a word-frequency map
(def words '(the cat sat on the mat the cat ran))
(def freq (frequencies words))
(println (get freq 'the) (get freq 'cat) (get freq 'dog 0))
(println (filter (lambda ([w n]) (> n 1)) freq))
