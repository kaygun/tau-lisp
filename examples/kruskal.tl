; Randomized Kruskal for an undirected, unweighted graph. Each edge is a set
; containing its two endpoints. Taking the edges in random order and keeping
; each one that joins two different trees gives a random spanning forest.
(import random (any? :from seq))

(def G #{#{0 1} #{1 2} #{1 3} #{2 3}
        #{0 4} #{4 5} #{3 5} #{0 5}})

; The vertices connected to v in forest: grow the set by every edge that
; touches it until nothing changes.
(defun reachable (v forest)
  (loop ((seen #{v}))
    (let ((grown (foldl (lambda (s e) (if (any? (contains? s _) e) (into s e) s))
                        seen forest)))
      (if (= grown seen) seen (recur grown)))))

; Adding edge closes a cycle when its endpoints are already connected.
(defun creates-cycle? (edge forest)
  (let (([u v] (into [] edge)))
    (contains? (reachable u forest) v)))

(defun kruskal (graph)
  (foldl (lambda (forest edge)
           (if (creates-cycle? edge forest) forest (conj forest edge)))
         #{} (random/shuffle graph)))

(random/seed! 42)
(def tree (kruskal G))
(println "spanning forest:" tree)
(println "selected edges:" (count tree))
