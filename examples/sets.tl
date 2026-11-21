; Sets and maps: a prime sieve, set algebra, and a word-frequency table.
(import (frequencies sum :from seq) set)

; sieve: remove multiples of each prime from a set of candidates
(defun primes-below (n)
  (loop ((p 2) (left (into #{} (range 2 n))))
    (if (> (* p p) n)
        left
        (recur (+ p 1)
               (if (contains? left p)
                   (foldl disj left (range (* p p) n p))
                   left)))))

(def ps (primes-below 100))
(println (count ps) "primes below 100")
(println (sum ps))

; set algebra from the set module; any collection can be an argument
(def odds (into #{} (range 1 30 2)))
(println (count (set/intersection ps odds)) (set/difference (set/intersection ps (range 30)) odds))
(println (= (set/union #{1 2} #{2 3}) #{3 2 1}) (set/subset? #{2 3} ps))
(println (set/subsets #{:a :b :c} 2))

; use the standard sequence helper to build a word-frequency map
(def words '(the cat sat on the mat the cat ran))
(def freq (frequencies words))
(println (get freq 'the) (get freq 'cat) (get freq 'dog 0))
(println (filter (lambda ([w n]) (> n 1)) freq))
