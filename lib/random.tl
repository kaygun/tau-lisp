; random: pseudo-random values. Not suitable for cryptographic use.
;   (import random) or (import (random-int choice shuffle seed! :from random))

(def random %random)                                   ; float in [0, 1)
(def random-int %random-int)                           ; (random-int n): integer in [0, n)
(def seed! %random-seed)                               ; (seed! integer): reset the generator

(defun choice (c)
  (let ((n (count c)))
    (if (= n 0) nil
        (get (if (vector? c) c (seq c)) (random-int n)))))

(def shuffle %random-shuffle)                         ; a shuffled vector of elements
