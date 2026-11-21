; Planarity of small graphs by Wagner's theorem: a graph is planar exactly
; when it has neither K5 nor K3,3 as a minor. A minor is what remains after
; deleting vertices and edges and contracting edges. This searches over
; deletions and contractions. The search is exponential: a planar graph has to
; be searched completely, and the icosahedron (12 vertices, 30 edges) is
; already out of reach.
;
; A graph is a set of edges #{u v}; isolated vertices never matter here.
(import (find-first any? every? concat :from seq))

(defun union (a b) (foldl conj a b))
(defun vertices (g) (foldl union #{} g))
(defun degree (g v) (count (filter (contains? _ v) g)))

(defun delete-vertex (g v) (filter (lambda (e) (not (contains? e v))) g))

; Merge v into u. Loops disappear and parallel edges collapse.
(defun contract (g e)
  (let (([u v] (into [] e)))
    (foldl (lambda (out edge)
             (let ((merged (into #{} (map (lambda (x) (if (= x v) u x)) edge))))
               (if (= (count merged) 2) (conj out merged) out)))
           #{} (disj g e))))

; K5 and K3,3 have minimum degree 3, so deleting a vertex of degree at most 1,
; or contracting an edge at a vertex of degree 2, keeps every such minor.
(defun simplify (g)
  (let ((v (find-first (lambda (v) (<= (degree g v) 2)) (vertices g))))
    (cond ((= v nil) g)
          ((<= (degree g v) 1) (simplify (delete-vertex g v)))
          (else (simplify (contract g (find-first (contains? _ v) g)))))))

(defun subsets (xs k)
  (cond ((= k 0) '(#{}))
        ((= xs nil) nil)
        (else (concat (map (conj _ (car xs)) (subsets (cdr xs) (dec k)))
                      (subsets (cdr xs) k)))))

(defun cross (a b) (foldl (lambda (out x) (into out (map (lambda (y) [x y]) b))) [] a))

(defun edge? (g a b) (contains? g #{a b}))

(defun has-k5? (g)
  (any? (lambda (s) (every? (lambda ([a b]) (edge? g a b))
                            (filter (lambda ([a b]) (< (compare a b) 0))
                                    (cross s s))))
        (subsets (seq (vertices g)) 5)))

(defun has-k33? (g)
  (let ((vs (vertices g)))
    (any? (lambda (a) (every? (lambda ([x y]) (edge? g x y)) (cross a (foldl disj vs a))))
          (subsets (seq vs) 3))))

(defun direct-hit? (g)
  (let ((n (count (vertices g))))
    (or (and (>= n 5) (has-k5? g)) (and (>= n 6) (has-k33? g)))))

; Depth-first search over minors. A graph is checked for a K5 or K3,3
; subgraph only once it has at most 6 vertices, since deleting vertices
; reaches any such subgraph. seen holds the graphs already explored.
(defun search (g seen)
  (let ((n (count (vertices g)))
        (seen (conj seen g)))
    (cond ((< (count g) 9) [nil seen])
          ((and (<= n 6) (direct-hit? g)) [t seen])
          ((<= n 5) [nil seen])
          (else
           (loop ((cs (concat (map (lambda (v) (simplify (delete-vertex g v))) (seq (vertices g)))
                              (map (lambda (e) (simplify (contract g e))) (seq g))))
                  (seen seen))
             (match cs
               (nil [nil seen])
               ((c & more)
                (if (contains? seen c)
                    (recur more seen)
                    (let (([found seen] (search c seen)))
                      (if found [t seen] (recur more seen)))))))))))

(defun planar? (g) (not ((search (simplify g) #{}) 0)))

(defun graph (edges) (into #{} (map (into #{} _) edges)))
(defun cycle-edges (vs) (map (lambda (i) [(vs i) (vs (mod (inc i) (count vs)))]) (range (count vs))))
(defun complete (n) (graph (filter (lambda ([a b]) (< a b)) (cross (range n) (range n)))))

(def examples
  [["K4" (complete 4)]
   ["K5" (complete 5)]
   ["K3,3" (graph (cross [0 1 2] [3 4 5]))]
   ["K3,3 minus an edge" (disj (graph (cross [0 1 2] [3 4 5])) #{0 3})]
   ["cube" (graph (concat (cycle-edges [0 1 2 3]) (cycle-edges [4 5 6 7])
                          [[0 4] [1 5] [2 6] [3 7]]))]
   ["octahedron" (disj (complete 6) #{0 1} #{2 3} #{4 5})]
   ["wheel W7" (graph (concat (cycle-edges [1 2 3 4 5 6 7]) (map (lambda (i) [0 i]) (range 1 8))))]
   ["Petersen" (graph (concat (cycle-edges [0 1 2 3 4]) (cycle-edges [5 7 9 6 8])
                              (map (lambda (i) [i (+ 5 i)]) (range 5))))]])

(map (lambda ([name g])
       (println (format "~a: ~d vertices, ~d edges, ~a" name (count (vertices g)) (count g)
                        (if (planar? g) "planar" "not planar"))))
     examples)
