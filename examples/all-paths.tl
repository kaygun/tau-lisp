; Enumerate simple paths in a graph represented as a map from vertices to
; sets of neighbors. Paths are vectors, and the result is a set of vectors.

(def G {0 #{1 2}
        1 #{3 4}
        2 #{3 4}
        3 #{5}
        4 #{5}})

(defun union (a b) (foldl conj a b))

; Remove v and every incident edge, while retaining the other vertices.
(defun remove-edges (v graph)
  (foldl (lambda (out [vertex neighbors])
           (if (= vertex v)
               out
               (assoc out vertex (disj neighbors v))))
         {} graph))

; Extend each partial path by a, then recursively follow each neighbor after
; removing a. Removing visited vertices makes every returned path simple.
(defun all-paths-from (a b graph partial-paths)
  (let ((extended (map (lambda (path) (conj path a)) partial-paths)))
    (cond ((= a b) (into #{} extended))
          ((not (contains? graph a)) #{})
          (else
           (let ((smaller (remove-edges a graph)))
             (foldl
              (lambda (paths neighbor)
                (union paths (all-paths-from neighbor b smaller extended)))
              #{} (get graph a)))))))

(defun all-paths (a b graph)
  (all-paths-from a b graph #{[]}))

; A complete graph on vertices 0 through n-1.
(defun complete-graph (n)
  (foldl (lambda (graph vertex)
           (assoc graph vertex
                  (foldl (lambda (neighbors other)
                           (if (= vertex other) neighbors (conj neighbors other)))
                         #{} (range n))))
         {} (range n)))

(println (all-paths 0 5 G))
(println "paths in complete graph K5:" (count (all-paths 0 4 (complete-graph 5))))
