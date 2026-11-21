; De Bruijn sequences from Euler circuits. B(k, n) is a cyclic sequence over
; the symbols 0..k-1 in which every word of length n appears exactly once.
; In the de Bruijn graph the vertices are the words of length n-1, and each
; word w of length n is an edge from its first n-1 symbols to its last n-1.
; Every vertex has k edges in and k edges out, so the graph has an Euler
; circuit, and the circuit's edges, in order, spell B(k, n).
(import (drop repeat :from seq) (join :from string))

; Following edge s from vertex v: drop v's first symbol and append s.
(defun follow (v s) (conj (into [] (drop 1 v)) s))

; Hierholzer's algorithm. used maps each vertex to how many of its k
; out-edges have been taken (they are taken in the order 0, 1, ..., k-1).
; Walk forward while the vertex on top of the stack has unused edges; when it
; has none, move it to the circuit. The circuit comes out in reverse.
(defun euler-circuit (k start)
  (loop ((stack (list start)) (used {}) (circuit nil))
    (match stack
      (nil circuit)
      ((v & below)
       (let ((s (get used v 0)))
         (if (< s k)
             (recur (cons (follow v s) stack) (assoc used v (inc s)) circuit)
             (recur below used (cons v circuit))))))))

; Consecutive vertices of the circuit differ by one new last symbol.
; This needs n >= 2, so that vertices are non-empty words.
(defun de-bruijn (k n)
  (let ((start (into [] (repeat (dec n) 0))))
    (map (lambda (v) (get v (- n 2))) (cdr (euler-circuit k start)) :type :vector)))

; Check: the k^n cyclic windows of length n are all different.
(defun window (s i n) (map (lambda (j) (s (mod (+ i j) (count s)))) (range n) :type :vector))
(defun valid? (s k n)
  (and (= (count s) (pow k n))
       (= (count (map (window s _ n) (range (count s)) :type :set)) (pow k n))))

(map (lambda ([k n])
       (let ((s (de-bruijn k n)))
         (println (format "B(~d,~d) ~a  valid: ~a" k n (join "" s) (valid? s k n)))))
     [[2 3] [2 4] [3 2] [3 3] [4 2]])
(println "B(2,10) has length" (count (de-bruijn 2 10)) "and is valid:" (valid? (de-bruijn 2 10) 2 10))
