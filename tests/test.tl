; --- basics, recursion, TCO
(defun fact (n) (if (= n 0) 1 (* n (fact (- n 1)))))
(print (fact 10))
(defun count-up (n acc) (if (= n 0) acc (count-up (- n 1) (+ acc 1))))
(print (count-up 1000000 0))

; --- literals
(print '(1 2 3) [1 (+ 1 1) 3] #{1 2 2 3} {:a 1 :b (+ 1 1)})
(def x 5)
(print `(a ,x ,@(list 1 2)) `[v ,x ,@[7 8]] `{:k ,x} `#{,x 6})

; --- immutable collections
(def v [1 2 3])
(print (assoc v 0 :z) v (conj v 4) (get v 1) (v 2))
(def m {:a 1})
(print (assoc m :b 2) m (dissoc (assoc m :b 2) :a) (m :a) (get m :zz :none))
(print (conj #{1 2} 3 1) (contains? #{1 2} 2) (= #{1 2} #{2 1}) (= {:a 1 :b 2} {:b 2 :a 1}))

; --- pattern-matching let
(let (((a b & rest) '(1 2 3 4))
      ([c _ d] [10 20 30])
      ({:name n :age age} {:name "ada" :age 36})
      ((p . q) '(x y z)))
  (print a b rest c d n age p q))

; --- pattern parameters and match
(defun swap ([a b]) [b a])
(print (swap [1 2]))
(defun len (xs)
  (match xs
    (() 0)
    ((_ & tl) (+ 1 (len tl)))))
(print (len '(a b c d)))
(defun classify (x)
  (match x
    (0 :zero)
    ([_ _] :pair)
    ({:type :circle :r r} (* 3 r r))
    ('hello :greeting)
    (n :when (< n 0) :negative)
    (_ :other)))
(print (classify 0) (classify -4) (classify [1 2]) (classify {:type :circle :r 2}) (classify 'hello) (classify 7))

; --- named closures: functions capture nothing
(defun scaled (v) (* v factor))      ; factor is free
(def factor 100)                    ; global fallback
(print (scaled 2))
(print (let ((factor 3)) (scaled 2)))    ; plain call: caller's environment
(closure tripler ((factor 3)))
(closure tenx ((factor 10) (offset 1)))
(print (with-closure tripler (scaled 2)) (with-closure tenx (+ offset (scaled 2))))
(print tenx (closure->map (extend-closure tenx {:factor 7})))
(print (with-closure (extend-closure tenx {:factor 7}) (scaled 2)))
; --- def, lambda, macros
(def sq (lambda (x) (* x x)))
(print (sq 7) ((lambda ([a b]) (+ a b)) [3 4]))
(defmacro unless (c & body) `(if ,c nil (do ,@body)))
(print (unless nil :ran) (unless t :ran))
(def counter (closure ((count 0))))
(defun bump () (+ count 1))
(print (with-closure counter (bump)))
(defun sum-to (n acc) (let ((m (- n 1))) (if (= n 0) acc (sum-to m (+ acc n)))))
(print (sum-to 100000 0))
; --- loop / recur
(print (loop ((i 0) (acc [])) (if (= i 5) acc (recur (+ i 1) (conj acc (* i i))))))
(print (loop (((x & xs) '(1 2 3 4)) (sum 0)) (if (= xs nil) (+ sum x) (recur xs (+ sum x)))))
(print (loop ((n 1000000) (acc 0)) (if (= n 0) acc (recur (- n 1) (+ acc 1)))))
; recur in functions (including pattern params and inside match/let)
(defun count-down (n acc) (if (= n 0) acc (recur (- n 1) (+ acc 1))))
(print (count-down 1000000 0))
(defun total ((x & xs) acc) (let ((s (+ acc x))) (match xs (() s) (_ (recur xs s)))))
(print (total '(1 2 3 4 5) 0))
(print ((lambda (n) (if (< n 10) (recur (* n 2)) n)) 1))
(print (apply count-down '(10 0)))
(defun inner-loop (n) (loop ((i 0)) (if (= i n) [:loop-done i] (recur (+ i 1)))))
(print (inner-loop 3))
(print "strings print readably" [1 "two"])
(println "println prints raw:" "two")
; --- floats
(print 1.5 -0.25 2.0 1e3 (+ 1 2.5) (* 2 0.5) (/ 6 3) (/ 1 2) (quot 7 2) (mod 7.5 2))
(print (< 1 1.5 2) (== 1 1.0) (= 1 1.0) (float 3) (int 3.9) (floor -1.5) (round 2.5))
(print (sqrt 16) (pow 2 10) (pow 2 0.5) (abs -3) (abs -3.5) (type 1.0) pi)

; --- map / filter / foldl / foldr
(print (map (lambda (x) (* x x)) '(1 2 3)) (map + [1 2 3] [10 20 30 40]) (map (lambda (x) (+ x 1)) #{1 2}))
(print (filter (lambda (x) (= (mod x 2) 0)) (range 10)) (filter (lambda (x) (> x 1)) [1 2 3]))
(print (filter (lambda ([k v]) (> v 1)) {:a 1 :b 2 :c 3}) (map (lambda ([k v]) k) {:a 1}))
(print (foldl - 0 '(1 2 3)) (foldr - 0 '(1 2 3)) (foldr cons nil [1 2 3]) (foldl + 0.0 (range 5)))
; callbacks run in the caller's environment, so they see the caller's locals
(defun scale-all (xs k) (map (lambda (x) (* x k)) xs))
(print (scale-all [1 2 3] 10))
(print (with-closure tenx (map scaled [1 2])))
; --- appends that share a buffer never disturb older versions
(def v1 [1 2])
(def v2 (conj v1 3))
(def v3 (conj v1 4))        ; must not clobber v2's 3
(def v4 (conj v2 5))
(def v5 (conj v2 6))
(print v1 v2 v3 v4 v5)
(def m1 {:a 1})
(def m2 (assoc m1 :b 2))
(def m3 (assoc m1 :c 3))
(def m4 (assoc m2 :a 9))
(print m1 m2 m3 m4)
(def s1 #{1})
(def s2 (conj s1 2))
(def s3 (conj s1 3))
(print s1 s2 s3 (disj s2 1) s2)
(let (([a & r] [1 2 3])) (print (conj r 9) r))
; --- hash tries: large maps, deletes, persistence, structured keys
(def big (foldl (lambda (m i) (assoc m i (* i i))) {} (range 5000)))
(print (count big) (get big 4999) (get big 5000 :none) (contains? big 1234))
(def half (foldl (lambda (m i) (dissoc m i)) big (range 0 5000 2)))
(print (count half) (get half 2 :gone) (get half 3) (count big) (get big 2))
(def none (foldl dissoc half (range 5000)))
(print none (count none) (= none {}) (dissoc {} :x))
(print (= (foldl conj #{} (range 100)) (foldl conj #{} (reverse (range 100)))))
(def keyed {[1 2] :vec '(1 2) :list #{1 2} :set {:a 1} :map "s" :str 1.5 :flt})
(print (get keyed [1 2]) (get keyed '(1 2)) (get keyed #{2 1}) (get keyed {:a 1}) (get keyed "s") (get keyed 1.5))
(print (get {0.0 :zero} -0.0) (contains? #{1} 1.0) (count (conj #{} 1 1.0)))
(print (count (foldl (lambda (s i) (conj s (str "k" i))) #{} (range 3000))))
; --- constant literals are shared; anything evaluated is rebuilt
(def lx 5)
(print [1 2] [1 lx] [1 [lx]] {:a 1} {:a lx} #{:k "s" 1.5} #{'a} [nil t] `[1 ,lx] `{:k ,lx})
(def lv [1 2])
(print (conj lv 3) (conj lv 4) lv (assoc lv 0 9) lv)
; --- core library: holes, threading, library functions
(def hk 10)
(print (map (+ hk _) [1 2 3]) (filter (< 2 _) '(1 2 3 4)) ((- _ _) 10 3) ((assoc {} _ _) :a 1))
(print (-> 5 (+ 1 _) (* 2 _) (- 100 _)) (-> 3 (* _ _) inc) (-> [1 2 3] (map (* 10 _) _) (foldl + 0 _)))
(defun scale (xs hk) (map (* hk _) xs))
(print (scale [1 2] 7) (let ((hk 3)) (map (+ hk _) [1])))
(print (keys {:a 1}) (vals {:a 1}) (reverse [1 2 3]) (foldr cons nil [1 2]) (into #{} [1 1 2]) (hash-map :a 1 :b 2))
(print (not nil) (atom? '(1)) (abs -3) (inc 1) (dec 1) (identity :x) (when t 1 2) (unless t 1))
; --- modules
(print (import mathx))
(print (mathx/square 4) (mathx/bump-square 2) (mathx/sq-of 3) mathx/answer mathx/data mathx/uses-map)
(print (map inc [1 2]))                    ; the core map, not mathx's
(import (square (bump-square bs) sq-of :from mathx) (geo.shapes g))
(print (square 5) (bs 1) (sq-of 6) (g/area 2) (g/area-via-alias 2) g/unit)
(import ((area circle-area) :from geo.shapes) (* :from mathx))
(print (circle-area 1) answer (helper 1))
(print geo.shapes/unit (= g/area geo.shapes/area))
(defun needs-y () (+ y 1))
(with-closure tripler (needs-y))       ; y missing from the closure -> error
(print "not reached")
