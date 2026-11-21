; Count connected components in an undirected graph represented as edge pairs.
; This follows the 2024-11-24 Common Lisp example, using sets to track vertices
; and visited vertices.
(import (first :from seq))

(def G '((0 1) (1 2) (1 3) (2 4) (3 4) (5 6) (6 7)
         (8 9) (8 10) (10 9) (9 11)
         (12 13) (13 14) (13 15) (14 15)))

(defun vertices (graph)
  (foldl (lambda (vs edge)
           (conj (conj vs (car edge)) (car (cdr edge))))
         #{} graph))

; Return all vertices adjacent to at least one vertex in xs.
(defun neighbors (xs graph)
  (foldl (lambda (ns edge)
           (let ((a (car edge)) (b (car (cdr edge))))
             (if (or (contains? xs a) (contains? xs b))
                 (conj (conj ns a) b)
                 ns)))
         #{} graph))

(defun component (graph start)
  (loop ((frontier start) (visited #{}))
    (if (= frontier #{})
        visited
        (let ((next (difference (neighbors frontier graph) visited)))
          (recur next (union visited frontier))))))

(defun connected-components (graph)
  (let ((all (vertices graph)))
    (loop ((remaining all) (count 0))
      (if (= remaining #{})
          count
          (let ((found (component graph (into #{} (list (first remaining))))))
            (recur (difference remaining found) (inc count)))))))

(defun union (a b) (foldl conj a b))
(defun difference (a b) (foldl disj a (seq b)))

(println (component G #{0}))
(println (component G #{5}))
(println (component G #{8}))
(println (component G #{13}))
(println (connected-components G))
