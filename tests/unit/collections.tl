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
  ; elements and keys compare in sorted order, not hash order: 1 < 3 decides
  (check (= [(compare #{1 7} #{3 8}) (compare #{3 8} #{1 7})] [-1 1]))
  (check (= [(compare {1 :a 7 :b} {3 :a 8 :b}) (compare {3 :a 8 :b} {1 :a 7 :b})] [-1 1]))
  (check (= (compare (into #{} (range 50)) (into #{} (reverse (range 50)))) 0))
  (check (= (compare (into #{} (range 50)) (into #{} (range 51))) -1))
  (check (= [(compare #{#{2} #{1}} #{#{1} #{3}}) (compare {#{1} :x} {#{1} :y})] [-1 -1]))
  (check (= (seq/sort [#{3} #{1 2} #{1} #{}]) [#{} #{1} #{1 2} #{3}]))
  (check (= (seq/sort [{:b 1} {:a 9} {:a 1}]) [{:a 1} {:a 9} {:b 1}])))
