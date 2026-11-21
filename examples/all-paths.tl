; Enumerate simple paths in a graph represented as a map from vertices to
; sets of neighbors. Paths are vectors, and the result is a set of vectors.

(def G {0 #{1 2}
        1 #{3 4}
        2 #{3 4}
        3 #{5}
        4 #{5}})

(defun union (a b) (foldl conj a b))

; Remove vertex v and every edge into it.
(defun remove-vertex (v graph)
  (foldl (lambda (out [u ns]) (if (= u v) out (assoc out u (disj ns v))))
         {} graph))

; Every simple path from a to b, each prefixed by path. Removing a before
; recursing keeps the paths simple.
(defun paths-from (a b graph path)
  (let ((path (conj path a)))
    (if (= a b)
        #{path}
        (let ((smaller (remove-vertex a graph)))
          (foldl (lambda (paths n) (union paths (paths-from n b smaller path)))
                 #{} (get graph a #{}))))))

(defun all-paths (a b graph) (paths-from a b graph []))

(defun complete-graph (n)
  (foldl (lambda (graph v)
           (assoc graph v (into #{} (filter (lambda (u) (not (= u v))) (range n)))))
         {} (range n)))

(println (all-paths 0 5 G))
(println "paths in complete graph K5:" (count (all-paths 0 4 (complete-graph 5))))
