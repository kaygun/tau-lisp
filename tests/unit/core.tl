; Core unit tests. Loaded by tests/unit.tl.
(import (deftest check check-error :from test))


(deftest recursion-and-tail-calls
  (defun fact (n) (if (= n 0) 1 (* n (fact (- n 1)))))
  (check (= (fact 10) 3628800))
  (defun count-up (n acc) (if (= n 0) acc (count-up (- n 1) (+ acc 1))))
  (check (= (count-up 1000000 0) 1000000))
  (defun count-down (n acc) (if (= n 0) acc (recur (- n 1) (+ acc 1))))
  (check (= (count-down 1000000 0) 1000000))
  (check (= (apply count-down '(10 0)) 10))
  (check (= ((lambda (n) (if (< n 10) (recur (* n 2)) n)) 1) 16))
  (defun total ((x & xs) acc) (let ((s (+ acc x))) (match xs (() s) (_ (recur xs s)))))
  (check (= (total '(1 2 3 4 5) 0) 15)))

(deftest loop-and-recur
  (check (= (loop ((i 0) (acc [])) (if (= i 5) acc (recur (+ i 1) (conj acc (* i i))))) [0 1 4 9 16]))
  (check (= (loop (((x & xs) '(1 2 3 4)) (s 0)) (if (= xs nil) (+ s x) (recur xs (+ s x)))) 10))
  (check (= (loop ((n 1000000) (acc 0)) (if (= n 0) acc (recur (- n 1) (+ acc 1)))) 1000000))
  (defun inner-loop (n) (loop ((i 0)) (if (= i n) [:done i] (recur (+ i 1)))))
  (check (= (inner-loop 3) [:done 3]))
  (check-error (loop ((i 0)) (recur 1 2))))

(deftest literals-and-quasiquote
  (def x 5)
  (check (= [1 (+ 1 1) 3] [1 2 3]))
  (check (= #{1 2 2 3} #{3 2 1}))
  (check (= `(a ,x ,@(list 1 2)) '(a 5 1 2)))
  (check (= `[v ,x ,@[7 8]] ['v 5 7 8]))
  (check (= `{:k ,x} {:k 5}))
  (check (= `#{,x 6} #{5 6})))

(deftest patterns
  (let (((a b & rest) '(1 2 3 4)) ([c _ d] [10 20 30]) ({:name n :age age} {:name "ada" :age 36})
        ((p . q) '(x y z)))
    (check (= [a b rest c d n age p q] [1 2 '(3 4) 10 30 "ada" 36 'x '(y z)])))
  (defun swap ([a b]) [b a])
  (check (= (swap [1 2]) [2 1]))
  (defun classify (x)
    (match x (0 :zero) ([_ _] :pair) ({:type :circle :r r} (* 3 r r)) ('hello :greeting)
             (n :when (< n 0) :negative) (_ :other)))
  (check (= (map classify [0 -4 [1 2] {:type :circle :r 2} 'hello 7])
            [:zero :negative :pair 12 :greeting :other]))
  (check-error (match 5 (0 :zero)))
  (check-error (let (([a b] [1]) ) a)))

(deftest repeated-pattern-variables
  (check (= (match '(1 2) ((x x) :same) (_ :different)) :different))
  (check (= (match '(1 1) ((x x) [:same x])) [:same 1]))
  (check (= (match {:a 3 :b 3} ({:a v :b v} v) (_ :no)) 3))
  (check (= (match '(- (* y 2) (* y 2)) (('- e e) 0) (e e)) 0))
  (check (= (let ((x 1)) (let ((x 2)) x)) 2))
  (check (= (let ((x 1) (x 2)) x) 2)))

(deftest numbers
  (check (= [(+ 1 2.5) (* 2 0.5) (/ 6 3) (/ 1 2) (quot 7 2) (mod 7.5 2)] [3.5 1.0 2 0.5 3 1.5]))
  (check (< 1 1.5 2))
  (check (== 1 1.0))
  (check (not (= 1 1.0)))
  (check (= [(float 3) (int 3.9) (floor -1.5) (round 2.5)] [3.0 3 -2 3]))
  (check (= [(sqrt 16) (pow 2 10) (abs -3) (abs -3.5) (type 1.0)] [4.0 1024 3 3.5 :float]))
  (check-error (quot 1 0)))

(deftest higher-order-functions
  (check (= (map (lambda (x) (* x x)) '(1 2 3)) '(1 4 9)))
  (check (= (map + [1 2 3] [10 20 30 40]) [11 22 33]))
  (check (= (map inc #{1 2}) #{2 3}))
  (check (= (filter (lambda (x) (= (mod x 2) 0)) (range 10)) '(0 2 4 6 8)))
  (check (= [(quot -1 3) (quot 7 -3) (quot -7 -3) (quot -9 3)] [-1 -2 3 -3]))
  (check (= nil (filter (lambda ([x y]) (not (= x (+ (* y (quot x y)) (mod x y)))))
                        (foldl (lambda (ps x) (into ps (map (lambda (y) [x y]) [-3 -2 2 3])))
                               nil (range -7 8)))))
  (check (= [(mod -1 3) (mod 7 -3) (mod -7 -3) (mod -9 3) (mod -7.5 2)] [2 1 2 0 0.5]))
  (check (= (filter (lambda ([k v]) (> v 1)) {:a 1 :b 2 :c 3}) {:b 2 :c 3}))
  (check (= (map (lambda ([k v]) k) {:a 1}) '(:a)))
  (check (= [(foldl - 0 '(1 2 3)) (foldr - 0 '(1 2 3)) (foldr cons nil [1 2 3])] [-6 2 '(1 2 3)])))

(deftest holes-and-threading
  (def hk 10)
  (check (= (map (+ hk _) [1 2 3]) [11 12 13]))
  (check (= (filter (< 2 _) '(1 2 3 4)) '(3 4)))
  (check (= ((- _ _) 10 3) 7))
  (check (= ((assoc {} _ _) :a 1) {:a 1}))
  (check (= (-> 5 (+ 1 _) (* 2 _) (- 100 _)) 88))
  (check (= (-> 3 (* _ _) inc) 10))
  (check (= (-> [1 2 3] (map (* 10 _) _) (foldl + 0 _)) 60))
  (defun scale (xs k) (map (* k _) xs))
  (check (= (scale [1 2] 7) [7 14])))

(deftest core-library
  (check (= [(keys {:a 1}) (vals {:a 1}) (reverse [1 2 3]) (into #{} [1 1 2]) (hash-map :a 1 :b 2)]
            ['(:a) '(1) '(3 2 1) #{1 2} {:a 1 :b 2}]))
  (check (= [(not nil) (atom? '(1)) (inc 1) (dec 1) (identity :x) (when t 1 2) (unless t 1)]
            [t nil 2 0 :x 2 nil]))
  (check (= [(and) (or) (and 1 nil 2) (or nil 3) (cond (nil 1) (else 2))] [t nil nil 3 2]))
  (check (= (map (lambda (p) (map p [1 "s" 'x [1] #{1} {:a 1} '(1) nil inc]))
                 [number? string? symbol? vector? set? map? list? fn?])
            [[t nil nil nil nil nil nil nil nil] [nil t nil nil nil nil nil nil nil]
             [nil nil t nil nil nil nil nil nil] [nil nil nil t nil nil nil nil nil]
             [nil nil nil nil t nil nil nil nil] [nil nil nil nil nil t nil nil nil]
             [nil nil nil nil nil nil t nil nil] [nil nil nil nil nil nil nil nil t]]))
  (def code '(when t (cond (nil 1) (else [(and 1 2) (or nil 3)]))))
  (check (= (eval code) [2 3]))
  (check (= code '(when t (cond (nil 1) (else [(and 1 2) (or nil 3)]))))))

(deftest errors
  (check (= (try (car 5) (catch e (str "caught: " e))) "caught: car: int is not a list"))
  (check (= (try (throw {:code 42}) (catch {:code c} c)) 42))
  (check (= (try (error "bad " 1) (catch e e)) "bad 1"))
  (check (= (try (try (throw :inner) (catch e (throw [:again e]))) (catch e e)) [:again :inner]))
  (def ran nil)
  (check (= (try :ok (finally (def ran t))) :ok))
  (check ran))

(deftest lexical-scope
  (defun adder (n) (lambda (x) (+ x n)))
  (check (= ((adder 1) 2) 3))
  (check (= (map (adder 10) [1 2]) [11 12])))

(deftest import-inside-a-module-function
  ; module names that are also core names (seq) are not renamed to core/...
  (import seq (sort :from seq))
  (check (= [(seq/first [1 2]) (sort [2 1])] [1 [1 2]])))

(deftest big-integers
  (def m 9223372036854775807)                            ; the largest long
  (check (= [(+ m 1) (* m 2) (- (- m) 2)]
            [9223372036854775808 18446744073709551614 -9223372036854775809]))
  (check (= (- (+ m 1) 1) m))                            ; shrinks back to a small integer
  (check (= (type (+ m 1)) :int))
  (check (number? (pow 2 100)))
  (check (= (pow 2 100) 1267650600228229401496703205376))
  (check (= 123456789012345678901234567890 (* 1234567890 100000000010000000001)))  ; literals read
  (check (= [(quot -9223372036854775808 -1) (abs -9223372036854775808)]
            [9223372036854775808 9223372036854775808]))
  (check (= [(/ (pow 2 100) (pow 2 98)) (type (/ (pow 2 100) 3))] [4 :float]))
  (check (= [(quot (pow 10 30) 7) (mod (pow 10 30) 7)] [142857142857142857142857142857 1]))
  (check (= [(quot (- (pow 10 30)) 7) (mod (- (pow 10 30)) 7)] [-142857142857142857142857142858 6]))
  (check (< (- (pow 2 80)) -5 (pow 2 70) 1.0e30 (pow 10 31)))
  (check (== (pow 2 70) (float (pow 2 70))))
  (check (not (= (pow 2 70) (float (pow 2 70)))))
  (check (= [(int 1.0e30) (floor 1.5e20)] [1000000000000000019884624838656 150000000000000000000]))
  (check (< 921.03 (log (pow 10 400)) 921.04))           ; beyond the range of a double
  (check (= ({(pow 2 80) :big} (* (pow 2 40) (pow 2 40))) :big))   ; hashing agrees with =
  (check (= (format "~d" (pow 2 70)) "1180591620717411303424"))
  (check (= [(pow -1 (pow 2 70)) (pow 1 (pow 2 70)) (pow 0 (pow 2 70))] [1 1 0]))
  (check-error (pow 2 (pow 2 70)))
  (let ((large (pow 2 100)))
    (check (= [(quot large -3) (mod large -3)
               (quot (- large) -3) (mod (- large) -3)
               (quot -3 (- large)) (mod -3 (- large))]
              [-422550200076076467165567735125 1
               422550200076076467165567735126 2
               1 (- large 3)])))
  (check-error (quot (pow 2 70) 0))
  (check-error (range (pow 2 70)))
  (check (= (get [1 2] (pow 2 70)) nil))
  (check-error ([1 2] (pow 2 70))))

(deftest module-names
  (import mathx)
  (check (= (mathx/tri 100) 5050))                       ; a defun-mem in a module
  (check (= (try (eval 'tri) (catch e e)) "unbound symbol: tri")))  ; ... is qualified, not global
