; Ford-Fulkerson maximum flow. Directed edges are [from to] map keys and
; their capacities are nonnegative integers.

(def G {[:a :b] 4 [:a :c] 6 [:b :d] 2 [:d :c] 1
        [:d :f] 2 [:c :e] 3 [:e :f] 3})

(defun reverse-edge (edge) [(get edge 1) (get edge 0)])

(defun outgoing-neighbors (graph vertex)
  (foldl (lambda (out [edge capacity])
           (if (and (= (get edge 0) vertex) (> capacity 0))
               (conj out (get edge 1))
               out))
         #{} graph))

; Depth-first search in the residual graph. Returns a vector of edges, or nil.
(defun find-path-from (graph vertex sink visited)
  (if (= vertex sink)
      []
      (loop ((neighbors (seq (outgoing-neighbors graph vertex)))
             (answer nil))
        (cond (answer answer)
              ((= neighbors nil) nil)
              ((contains? visited (car neighbors))
               (recur (cdr neighbors) nil))
              (else
               (let ((next (car neighbors)))
                 (let ((suffix (find-path-from graph next sink (conj visited next))))
                   (if suffix
                       (into [[vertex next]] suffix)
                       (recur (cdr neighbors) nil)))))))))

(defun find-path (graph source sink)
  (find-path-from graph source sink #{source}))

; Subtract the augmented path from residual capacities, then add reverse
; residual capacity so later paths can undo earlier choices.
(defun residual-graph (graph path amount)
  (let ((after-forward
         (foldl (lambda (out edge)
                  (let ((left (- (get out edge) amount)))
                    (if (= left 0) (dissoc out edge) (assoc out edge left))))
                graph path)))
    (foldl (lambda (out edge)
             (let ((back (reverse-edge edge)))
               (assoc out back (+ amount (get out back 0)))))
           after-forward path)))

(defun path-capacity (graph path)
  (foldl (lambda (capacity edge)
           (let ((edge-capacity (get graph edge)))
             (if (< edge-capacity capacity) edge-capacity capacity)))
         (get graph (get path 0)) path))

(defun add-path-flow (flow path amount)
  (foldl (lambda (out edge) (assoc out edge (+ amount (get out edge 0))))
         flow path))

; Cancel two-edge cycles so each pair of opposite directions is represented
; by its net flow in one direction, as in the article's clean step.
(defun clean-flow (flow)
  (loop ((entries (seq flow)) (seen #{}) (cleaned {}))
    (if (= entries nil)
        cleaned
        (let ((edge (get (car entries) 0)))
          (let ((back (reverse-edge edge)))
            (if (contains? seen edge)
                (recur (cdr entries) seen cleaned)
                (let ((net (- (get flow edge 0) (get flow back 0))))
                  (recur (cdr entries)
                         (conj (conj seen edge) back)
                         (cond ((> net 0) (assoc cleaned edge net))
                               ((< net 0) (assoc cleaned back (- net)))
                               (else cleaned))))))))))

(defun ford-fulkerson (graph source sink)
  (loop ((residual graph) (flow {}))
    (let ((path (find-path residual source sink)))
      (if (= path nil)
          (clean-flow flow)
          (let ((amount (path-capacity residual path)))
            (recur (residual-graph residual path amount)
                   (add-path-flow flow path amount)))))))

(defun flow-value (flow source)
  (foldl (lambda (total [edge amount])
           (cond ((= (get edge 0) source) (+ total amount))
                 ((= (get edge 1) source) (- total amount))
                 (else total)))
         0 flow))

(def flow (ford-fulkerson G :a :f))
(println "flow:" flow)
(println "maximum flow value:" (flow-value flow :a))
