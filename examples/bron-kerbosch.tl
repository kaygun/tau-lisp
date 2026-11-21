; Find every maximal clique in a simple undirected graph represented by a
; set of two-vertex edge sets.

(def G #{#{0 1} #{0 2} #{1 2}       ; maximal clique {0,1,2}
        #{1 3} #{2 3}               ; extends to maximal clique {1,2,3}
        #{3 4} #{4 5} #{3 5}})     ; maximal clique {3,4,5}

(defun union (a b) (foldl conj a b))
(defun intersection (a b) (filter (lambda (x) (contains? b x)) a))
(defun difference (a b) (foldl disj a b))

(defun vertices (graph)
  (foldl (lambda (vs edge) (union vs edge)) #{} graph))

(defun neighbors (vertex graph)
  (foldl (lambda (ns edge)
           (cond ((contains? edge vertex) (union ns (difference edge #{vertex})))
                 (else ns)))
         #{} graph))

; Bron-Kerbosch without pivoting. P contains candidates, X contains vertices
; already explored at this recursion level, and R is the clique being grown.
(defun bron-kerbosch-step (graph p x r)
  (if (and (= p #{}) (= x #{}))
      #{r}
      (loop ((todo (seq p))
             (candidates p)
             (excluded x)
             (cliques #{}))
        (if (= todo nil)
            cliques
            (let ((v (car todo))
                  (adjacent (neighbors (car todo) graph)))
              (recur (cdr todo)
                     (disj candidates v)
                     (conj excluded v)
                     (union cliques
                            (bron-kerbosch-step graph
                                                (intersection candidates adjacent)
                                                (intersection excluded adjacent)
                                                (conj r v)))))))))

(defun bron-kerbosch (graph)
  (bron-kerbosch-step graph (vertices graph) #{} #{}))

(println (bron-kerbosch G))
