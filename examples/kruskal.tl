; Randomized Kruskal for an undirected, unweighted graph. Each edge is a set
; containing its two endpoints. The result is a spanning forest.
(import random)

(def G #{#{0 1} #{1 2} #{1 3} #{2 3}
        #{0 4} #{4 5} #{3 5} #{0 5}})

(defun union (a b) (foldl conj a b))
(defun intersection (a b) (filter (lambda (x) (contains? b x)) a))
(defun subset? (a b) (foldl (lambda (ok x) (and ok (contains? b x))) t a))

; Follow all already-connected components touched by path. If an edge lies
; entirely inside the accumulated vertices, adding path would close a cycle.
(defun creates-cycle? (path graph)
  (loop ((edges (seq graph)))
    (if (= edges nil)
        nil
        (let ((edge (car edges)))
          (if (= (intersection path edge) #{})
              (recur (cdr edges))
              (if (subset? edge path)
                  t
                  (creates-cycle? (union path edge) (disj graph edge))))))))

(defun kruskal (graph)
  (loop ((remaining (into [] graph)) (tree #{}))
    (if (= remaining [])
        tree
        (let ((edge (random/choice remaining)))
          (recur (into [] (filter (lambda (candidate) (not (= candidate edge))) remaining))
                 (if (creates-cycle? edge tree) tree (conj tree edge)))))))

(random/seed! 42)
(def tree (kruskal G))
(println "spanning forest:" tree)
(println "selected edges:" (count tree))
