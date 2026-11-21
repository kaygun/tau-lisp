; Count connected components in an undirected graph represented as edge pairs,
; using sets to track the frontier and the visited vertices.
(import (first :from seq))

(def G '((0 1) (1 2) (1 3) (2 4) (3 4) (5 6) (6 7)
         (8 9) (8 10) (10 9) (9 11)
         (12 13) (13 14) (13 15) (14 15)))

(defun union (a b) (foldl conj a b))
(defun difference (a b) (foldl disj a b))

(defun vertices (graph)
  (foldl (lambda (vs (a b)) (conj vs a b)) #{} graph))

; All vertices adjacent to at least one vertex in xs.
(defun neighbors (xs graph)
  (foldl (lambda (ns (a b))
           (if (or (contains? xs a) (contains? xs b)) (conj ns a b) ns))
         #{} graph))

(defun component (graph start)
  (loop ((frontier start) (visited #{}))
    (if (= frontier #{})
        visited
        (recur (difference (neighbors frontier graph) visited)
               (union visited frontier)))))

(defun connected-components (graph)
  (loop ((remaining (vertices graph)) (n 0))
    (if (= remaining #{})
        n
        (recur (difference remaining (component graph #{(first remaining)}))
               (inc n)))))

(println (map (component G _) [#{0} #{5} #{8} #{13}]))
(println (connected-components G))
