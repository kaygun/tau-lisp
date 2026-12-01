; Collections unit tests. Loaded by tests/unit.tl.
(import (deftest check check-error :from test) seq io)


(deftest immutable-collections
  (def v [1 2 3])
  (check (= (assoc v 0 :z) [:z 2 3]))
  (check (= v [1 2 3]))
  (check (= (conj v 4) [1 2 3 4]))
  (check (= [(get v 1) (v 2)] [2 3]))
  (def m {:a 1})
  (check (= (assoc m :b 2) {:a 1 :b 2}))
  (check (= (dissoc (assoc m :b 2) :a) {:b 2}))
  (check (= [(m :a) (get m :zz :none)] [1 :none]))
  (check (= (conj #{1 2} 3 1) #{1 2 3}))
  (check (contains? #{1 2} 2))
  (check (= {:a 1 :b 2} {:b 2 :a 1})))

(deftest shared-buffers-keep-old-versions
  (def v1 [1 2])
  (def v2 (conj v1 3))
  (def v3 (conj v1 4))
  (def v5 (conj v2 6))
  (check (= [v1 v2 v3 v5] [[1 2] [1 2 3] [1 2 4] [1 2 3 6]]))
  (let ((v [1 2]))
    (check (= (assoc v 2 3 0 :a 3 4 1 :b 0 :c) [:c :b 3 4]))
    (check (= (conj v 5) [1 2 5])))
  (def m1 {:a 1})
  (def m2 (assoc m1 :b 2))
  (check (= [m1 m2 (assoc m1 :c 3) (assoc m2 :a 9)] [{:a 1} {:a 1 :b 2} {:a 1 :c 3} {:a 9 :b 2}]))
  (def s1 #{1})
  (check (= [(conj s1 2) (conj s1 3) (disj (conj s1 2) 1) s1] [#{1 2} #{1 3} #{2} #{1}]))
  (let (([a & r] [1 2 3])) (check (= [(conj r 9) r] [[2 3 9] [2 3]])))
  (def lv [1 2])
  (check (= [(conj lv 3) (conj lv 4) lv] [[1 2 3] [1 2 4] [1 2]])))

(deftest hash-tries
  (def big (foldl (lambda (m i) (assoc m i (* i i))) {} (range 5000)))
  (check (= (count big) 5000))
  (check (= (get big 4999) 24990001))
  (check (= (get big 5000 :none) :none))
  (def half (foldl (lambda (m i) (dissoc m i)) big (range 0 5000 2)))
  (check (= [(count half) (get half 2 :gone) (get half 3) (count big)] [2500 :gone 9 5000]))
  (check (= (foldl dissoc half (range 5000)) {}))
  (check (= (foldl conj #{} (range 100)) (foldl conj #{} (reverse (range 100)))))
  (def keyed {[1 2] :vec '(1 2) :list #{1 2} :set {:a 1} :map "s" :str 1.5 :flt})
  (check (= (map (get keyed _) [[1 2] '(1 2) #{2 1} {:a 1} "s" 1.5]) [:vec :list :set :map :str :flt]))
  (check (= (get {0.0 :zero} -0.0) :zero))
  ; This integer and 0.0 share the full hash but are distinct keys.
  (let ((m {1540483477 :integer 0.0 :float})
        (updated (assoc m -0.0 :updated))
        (s #{1540483477 0.0}))
    (check (= [(get m 0.0) (get updated 0.0) (count updated)] [:float :updated 2]))
    (check (= (dissoc updated 1540483477 :missing) {0.0 :updated}))
    (check (= [(conj s -0.0) (disj s -0.0)] [s #{1540483477}])))
  (check (not (contains? #{1} 1.0)))
  (check (= (count (foldl (lambda (s i) (conj s (str "k" i))) #{} (range 3000))) 3000)))

(deftest counting-lists
  (check (= [(count nil) (count '(1 2 3)) (count '(1 2 . 3)) (count (range 1000))] [0 3 2 1000]))
  (check (= [(seq/sort nil) (seq/sort '(1)) (seq/sort '(2 1))] [nil '(1) '(1 2)]))
  (check-error (io/spawn []))
  (check-error (io/spawn nil)))

(deftest ordering-sets-and-maps
  (check (= [(compare #{1 2} #{1 3}) (compare #{1 2 3} #{1 2}) (compare #{} #{}) (compare #{} #{1})]
            [-1 1 0 -1]))
  (check (= [(compare {:a 1} {:a 2}) (compare {:a 1} {:b 0}) (compare {:a 1 :b 2} {:b 2 :a 1})
             (compare {:a 1} {:a 1 :b 0})]
            [-1 -1 0 -1]))
  ; numbers of every kind: ints before equal floats, NaN after everything
  (def nan (- (exp 1000.0) (exp 1000.0)))
  (check (= [(compare 1 1.0) (compare 1.0 1) (compare (pow 2 70) 1.0e30) (compare nan 1) (compare 1 nan) (compare nan nan)]
            [-1 1 -1 1 -1 0]))
  ; elements and keys compare in sorted order, not hash order: 1 < 3 decides
  (check (= [(compare #{1 7} #{3 8}) (compare #{3 8} #{1 7})] [-1 1]))
  (check (= [(compare {1 :a 7 :b} {3 :a 8 :b}) (compare {3 :a 8 :b} {1 :a 7 :b})] [-1 1]))
  (check (= (compare (into #{} (range 50)) (into #{} (reverse (range 50)))) 0))
  (check (= (compare (into #{} (range 50)) (into #{} (range 51))) -1))
  (check (= [(compare #{#{2} #{1}} #{#{1} #{3}}) (compare {#{1} :x} {#{1} :y})] [-1 -1]))
  (check (= (seq/sort [#{3} #{1 2} #{1} #{}]) [#{} #{1} #{1 2} #{3}]))
  (check (= (seq/sort [{:b 1} {:a 9} {:a 1}]) [{:a 1} {:a 9} {:b 1}])))

(deftest result-types
  (check (= (map inc [1 2 3] :type :set) #{2 3 4}))
  (check (= (map inc '(1 2) :type :vector) [2 3]))
  (check-error (map inc [1] :type 'vector))
  (check (= (map + [1 2] [10 20] :type :list) '(11 22)))
  (check (= (map (lambda ([k v]) [k (* 10 v)]) {:a 1 :b 2} :type :map) {:a 10 :b 20}))
  (check (= (map inc (range 3) :type :vector) [1 2 3]))
  (check (= (filter (lambda (x) (> x 1)) [1 2 3] :type :list) '(2 3)))
  (check (= (filter (lambda (x) (> x 1)) '(1 2 3 3) :type :set) #{2 3}))
  (let ((map-args '((1 2) :type :vector (10 20)))
        (filter-args '((1 2) :type :vector)))
    (check (= (apply map + map-args) [11 22]))
    (check (= (apply map + map-args) [11 22]))
    (check (= (apply filter (lambda (x) (> x 1)) filter-args) [2]))
    (check (= filter-args '((1 2) :type :vector))))
  (check-error (map inc [1] :type :bag))
  (check-error (map inc [1] :type))
  (check-error (map (lambda (x) x) [1 2] :type :map)))

(deftest collection-traversal
  (let ((m {:a nil :b 2 :c 3}) (s #{3 nil 2}))
    (check (= (map list [nil 1 2] (seq m) '(nil x . tail) :type :list)
              (map list '(nil 1) m '(nil x))))
    (check (= (foldl (lambda (acc x) (cons x acc)) nil m) (reverse (seq m))))
    (check (= (filter (lambda (_) t) s :type :list) (seq s)))
    (check (= (seq/sort m) (seq/sort (seq m)))))
  (check-error (map list [] :bad)))

(deftest vector-index-errors
  (check (= (try ([1 2 3] 3) (catch e e)) "vector index 3 out of range for a vector of length 3"))
  (check-error ([1 2] -1))
  (check (= [([1 2] 5 :d) (get [1 2] 5) (get [1 2] -1) ({:a 1} :b)] [:d nil nil nil]))
  (check (= (try (get [1 2] nil) (catch e e)) "get: vector index must be an integer, got nil")))

(deftest memoization
  (defun-mem fib (n) (if (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))
  (check (= (fib 90) 2880067194370816120))
  (defun-mem maybe (x) (if (= x 0) nil x))
  (check (= [(maybe 0) (maybe 0) (maybe 3)] [nil nil 3]))   ; a nil result is cached too
  (def sq (memoize (lambda (x y) (* x y))))
  (check (= [(sq 3 4) (sq 3 4) (sq 4 3)] [12 12 12])))
