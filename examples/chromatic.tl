; Chromatic polynomials by deletion and contraction. P(G, k) counts the
; proper colourings of G with k colours, and for any edge e
;   P(G) = P(G - e) - P(G / e),
; where G - e deletes e and G / e merges its endpoints. A graph with no edges
; on n vertices has P = k^n.
;
; A graph is {:vertices #{...} :edges #{#{u v} ...}}. A polynomial is a
; vector of coefficients, constant term first.
(import (first concat mapcat repeat :from seq))

(defun poly-sub (a b)
  (let ((n (if (> (count a) (count b)) (count a) (count b))))
    (map (lambda (i) (- (get a i 0) (get b i 0))) (range n) :type :vector)))

(defun monomial (n) (conj (into [] (repeat n 0)) 1))

(defun poly-eval (poly k) (foldr (lambda (c acc) (+ c (* k acc))) 0 poly))

(defun poly-str (poly)
  (let ((terms (filter (lambda ([c _]) (not (= c 0)))
                       (map (lambda (c i) [c i]) poly (range (count poly))))))
    (foldl (lambda (out [c i])
             (let ((term (cond ((= i 0) (str (abs c)))
                               ((= (abs c) 1) (if (= i 1) "k" (str "k^" i)))
                               ((= i 1) (str (abs c) "k"))
                               (else (str (abs c) "k^" i)))))
               (cond ((= out "") (if (< c 0) (str "-" term) term))
                     ((< c 0) (str out " - " term))
                     (else (str out " + " term)))))
           "" (reverse terms))))

(defun delete-edge (graph e) (assoc graph :edges (disj (graph :edges) e)))

; Merge v into u. Edges that become parallel collapse, since edges form a set.
(defun contract-edge ({:vertices vs :edges es} e)
  (let (([u v] (into [] e))
        (rename (lambda (x) (if (= x v) u x))))
    {:vertices (disj vs v)
     :edges (foldl (lambda (out edge)
                     (let ((merged (map rename edge :type :set)))
                       (if (= (count merged) 2) (conj out merged) out)))
                   #{} (disj es e))}))

; Deletion and contraction reach the same smaller graphs along many paths,
; so the function is memoized.
(defun-mem chromatic (graph)
  (if (= (graph :edges) #{})
      (monomial (count (graph :vertices)))
      (let ((e (first (graph :edges))))
        (poly-sub (chromatic (delete-edge graph e))
                  (chromatic (contract-edge graph e))))))

(defun graph (n edges)
  {:vertices (into #{} (range n)) :edges (map (into #{} _) edges :type :set)})

(defun cycle (n) (graph n (map (lambda (i) [i (mod (inc i) n)]) (range n))))
(defun complete (n)
  (graph n (mapcat (lambda (i) (map (lambda (j) [i j]) (range (inc i) n))) (range n))))
(defun path (n) (graph n (map (lambda (i) [i (inc i)]) (range (dec n)))))

; The Petersen graph: an outer 5-cycle, an inner pentagram, and spokes.
(def petersen
  (graph 10 (concat (map (lambda (i) [i (mod (inc i) 5)]) (range 5))
                    (map (lambda (i) [(+ 5 i) (+ 5 (mod (+ i 2) 5))]) (range 5))
                    (map (lambda (i) [i (+ 5 i)]) (range 5)))))

(defun report (name g)
  (let ((poly (chromatic g)))
    (println (format "~a: ~a" name (poly-str poly)))
    (println (format "  colourings with 1..4 colours: ~a"
                     (map (poly-eval poly _) [1 2 3 4])))))

(report "path P4" (path 4))
(report "cycle C5" (cycle 5))
(report "complete K4" (complete 4))
(report "cube" (graph 8 (concat (map (lambda (i) [i (mod (inc i) 4)]) (range 4))
                               (map (lambda (i) [(+ 4 i) (+ 4 (mod (inc i) 4))]) (range 4))
                               (map (lambda (i) [i (+ 4 i)]) (range 4)))))
(report "Petersen" petersen)
