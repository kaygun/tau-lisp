; Global minimum cut for a connected, undirected graph with nonnegative
; integer edge weights. Edges are map keys: #{u v} -> weight. During
; contraction, a vertex is itself a set of original vertices.

(def G {#{1 2} 2  #{1 5} 3
        #{2 5} 2  #{2 3} 3  #{2 6} 2
        #{3 4} 4  #{3 7} 2
        #{4 7} 2  #{4 8} 2
        #{5 6} 3
        #{6 7} 1
        #{7 8} 3})

(import (union difference :from set))

(defun graph-vertices (graph) (apply union (keys graph)))

; A supervertex is a set of original vertices; an original vertex is not.
(defun as-set (v) (if (set? v) v #{v}))

; Weight of the cut separating v from every other current vertex.
(defun cut-weight (graph v)
  (foldl (lambda (total [edge weight])
           (if (contains? edge v) (+ total weight) total))
         0 graph))

; One maximum-adjacency phase. Start from a stable member of the vertex set;
; each following vertex maximizes its total edge weight to the growing set A.
; Returns the final two vertices (s, t) in phase order.
(defun minimum-cut-phase (graph)
  (let ((vertices (graph-vertices graph))
        (start (car (seq vertices))))
    (when (< (count vertices) 2) (error "minimum-cut-phase: graph needs two vertices"))
    (loop ((order [start])
           (remaining (disj vertices start)))
      (if (= remaining #{})
          [(get order (- (count order) 2)) (get order (- (count order) 1))]
          (let ((chosen
                 (foldl
                  (lambda (best v)
                    (let ((score (foldl (lambda (n a)
                                          (+ n (get graph #{v a} 0)))
                                        0 order)))
                      (if (or (= best nil) (> score (get best 1))) [v score] best)))
                  nil (seq remaining))))
            (recur (conj order (get chosen 0))
                   (disj remaining (get chosen 0))))))))

(defun add-weight (graph edge weight)
  (assoc graph edge (+ weight (get graph edge 0))))

; Contract a and b into the set of their original vertices. Parallel edges
; are added; self-loops disappear.
(defun shrink-graph (graph a b)
  (let ((merged (union (as-set a) (as-set b))))
    (foldl
     (lambda (out [edge weight])
       (let ((has-a (contains? edge a))
             (has-b (contains? edge b)))
         (cond ((and has-a has-b) out)
               ((or has-a has-b)
                (let ((other (car (seq (difference edge #{a b})))))
                  (add-weight out #{merged other} weight)))
               (else (add-weight out edge weight)))))
     {} graph)))

; Returns [weight side-a side-b]. The first side is a set of original
; vertices, even after its members have been contracted into supervertices.
(defun stoer-wagner (graph)
  (let ((original-vertices (graph-vertices graph)))
    (when (< (count original-vertices) 2)
      (error "stoer-wagner: graph needs at least two vertices"))
    (loop ((best-weight (foldl + 0 (vals graph)))
           (best-side original-vertices)
           (current graph))
      (if (<= (count (graph-vertices current)) 1)
          [best-weight best-side (difference original-vertices best-side)]
          (let (([s last-v] (minimum-cut-phase current))
                (weight (cut-weight current last-v))
                (next (shrink-graph current s last-v)))
            (if (< weight best-weight)
                (recur weight (as-set last-v) next)
                (recur best-weight best-side next)))))))

(println "minimum cut:" (stoer-wagner G))
