; Libraries unit tests. Loaded by tests/unit.tl.
(import (deftest check check-error :from test) seq)


(deftest strings-and-format
  (import (split strip lstrip lower upper replace join find starts-with? substring chars to-number :from string))
  (check (= (format "x = ~a and y = ~a" 10 "str1") "x = 10 and y = str1"))
  (check (= (format "~s ~a ~d ~,2f ~~~%" "q" "q" 3 pi) "\"q\" q 3 3.14 ~\n"))
  (check-error (format "~a ~a" 1))
  (check-error (format "~d" 1.5))
  (check (= (split "  a b\tc  ") '("a" "b" "c")))
  (check (= (split "a,b,,c" ",") '("a" "b" "" "c")))
  (check (= [(strip "  hi  ") (lstrip "xxhi" "x") (lower "MiX") (upper "MiX")] ["hi" "hi" "mix" "MIX"]))
  (check (= [(replace "a-b-c" "-" "+") (join ", " [1 "two" :three]) (find "hello" "l" 3)]
            ["a+b+c" "1, two, :three" 3]))
  (check (starts-with? "hello" "he"))
  (check (= [(substring "hello" -3) (chars "ab") (to-number "2.5") (to-number "x")] ["llo" '("a" "b") 2.5 nil]))
  (check-error (substring "abc" 2 9)))

(deftest string-pieces
  (import string)
  (check (= [(string/split "" ",") (string/split "") (string/split ",a," ",")] ['("") nil '("" "a" "")]))
  (check (= [(string/strip "   ") (string/rstrip "hi  ")] ["" "hi"]))
  (check (= [(string/substring "hello" 0 0) (string/substring "hello" 1 -1) (string/substring "hello" 0)]
            ["" "ell" "hello"]))
  (check (= [(string/chars "") (string/lower "")] [nil ""]))
  ; multibyte UTF-8 passes through byte for byte
  (check (= [(string/upper "é") (count (string/chars "é")) (apply str (string/chars "é"))] ["é" 2 "é"]))
  (check (= (string/split "α,β" ",") '("α" "β"))))

(deftest seq-elements
  (check (= [(seq/first [1 2]) (seq/second '(1 2)) (seq/last [1 2 3]) (seq/rest [1 2 3])] [1 2 3 '(2 3)]))
  (check (= [(seq/first nil) (seq/last [])] [nil nil]))
  (check (= (seq/index-of :c [:a :b :c]) 2))
  (check (= (seq/find-first (> _ 1) [1 2 3]) 2))
  (check (seq/any? (= _ 2) [1 2]))
  (check (not (seq/every? (< _ 5) [1 9]))))

(deftest seq-taking-apart
  (check (= (seq/take 2 [1 2 3]) [1 2]))
  (check (= (seq/take 5 '(1 2)) '(1 2)))
  (check (= (seq/drop 1 [1 2 3]) [2 3]))
  (check (= (seq/take-while (< _ 3) [1 2 3 1]) [1 2]))
  (check (= (seq/drop-while (< _ 3) '(1 2 3 1)) '(3 1)))
  (check (= (seq/partition 2 [1 2 3 4 5]) '([1 2] [3 4])))
  (check (= (seq/partition-all 2 '(1 2 3)) '((1 2) (3))))
  (check-error (seq/partition 0 [1])))

(deftest seq-combining
  (check (= (seq/zip [1 2] '(:a :b :c)) '([1 :a] [2 :b])))
  (check (= (seq/concat [1] '(2 3) #{}) '(1 2 3)))
  (check (= (seq/mapcat (lambda (x) [x x]) [1 2]) '(1 1 2 2)))
  (check (= (seq/flatten [1 [2 [3 '(4)]] 5]) '(1 2 3 4 5)))
  (check (= (seq/repeat 3 :x) '(:x :x :x)))
  (check (= (seq/remove (< _ 2) [1 2 3]) [2 3]))
  (check (= (seq/distinct [1 2 1 3 2]) [1 2 3])))

(deftest seq-sorting
  (check (= (seq/sort [3 1 2]) [1 2 3]))
  (check (= (seq/sort '("b" "a" "c")) '("a" "b" "c")))
  (check (= (seq/sort [3 1 2] >) [3 2 1]))
  (check (= (seq/sort [[2 1] [1 9] [1 2]]) [[1 2] [1 9] [2 1]]))
  (check (= (seq/sort-by count ["ccc" "a" "bb"]) ["a" "bb" "ccc"]))
  (check (= (seq/sort-by seq/first [[1 :a] [0 :b] [1 :c] [0 :d]]) [[0 :b] [0 :d] [1 :a] [1 :c]]))
  (check (= (seq/sort (range 10) (lambda (a b) (< (mod a 3) (mod b 3)))) '(0 3 6 9 1 4 7 2 5 8)))
  (check (= [(compare 1 2) (compare 2.5 2) (compare "b" "a") (compare [1 2] [1 2])] [-1 1 1 0])))

(deftest seq-summarizing
  (check (= (seq/group-by (mod _ 3) (range 7)) {0 [0 3 6] 1 [1 4] 2 [2 5]}))
  (check (= (seq/frequencies [:a :b :a]) {:a 2 :b 1}))
  (check (= [(seq/sum [1 2 3]) (seq/min [3 1 2]) (seq/max '("b" "c" "a"))] [6 1 "c"])))

(deftest random-library
  (import random)
  (random/seed! 12345)
  (let ((a (random/random-int 100)))
    (random/seed! 12345)
    (check (= (random/random-int 100) a)))
  (check (and (>= (random/random) 0) (< (random/random) 1)))
  (check (and (>= (random/random-int 7) 0) (< (random/random-int 7) 7)))
  (check-error (random/random-int 0))
  (check (contains? [1 2 3] (random/choice [1 2 3])))
  (check (= (count (random/shuffle [1 2 3 4])) 4)))

(deftest time-library
  (import time)
  (check (> (time/now) 0))
  (check (> (time/monotonic) 0))
  (check (= (count (time/elapsed (lambda () :done))) 2))
  (check-error (time/sleep -1)))

(deftest io-library
  (import io)
  (defun zeros (n) (io/with-open ((s "/dev/zero" :binary)) (io/read s n)))
  (check (= [(count (zeros 10000)) (zeros 0) (zeros 3)] [10000 [] [0 0 0]]))
  (check-error (zeros 2147483648))                      ; more than a vector holds
  (check (= (io/with-open ((s "/dev/null" :binary)) (io/read s 5)) nil))
  (check-error (io/close io/stdout))                    ; standard streams stay open
  (check-error (io/close io/stdin))
  (check-error (io/close io/stderr)))

(deftest regex-library
  (import regex)
  (check (regex/matches? "^[a-z]+$" "tau"))
  (check (not (regex/matches? "^[a-z]+$" "Tau1")))
  (check (= (regex/find "([a-z]+)-([0-9]+)" "id=abc-42!") ["abc-42" "abc" "42"]))
  (check (= (regex/find "(a)?b" "b") ["b" nil]))
  (check (= (regex/find "z+" "abc") nil))
  (check (= [(regex/find "(a)|(b)" "b") (regex/find "" "abc") (regex/find "b(c*)" "abd")]
            [["b" nil "b"] [""] ["b" ""]]))
  (check (= (regex/find "é(.)" "xéy") ["éy" "y"]))
  (check (= (regex/replace "[0-9]+" "a12b3" "#") "a#b#"))
  (check (= (regex/replace "x*" "ab" "-") "-a-b-"))
  (check (= (regex/replace "^a|b$" "aab" "x") "xax"))
  (check-error (regex/find "[" "x")))

(deftest set-library
  (import set)
  (check (= (set/union #{1 2} [2 3] '(4)) #{1 2 3 4}))
  (check (= [(set/union) (set/intersection [1 2]) (set/difference [1 1 2])] [#{} #{1 2} #{1 2}]))
  (check (= (set/intersection #{1 2 3} [2 3 4] #{3 9}) #{3}))
  (check (= (set/difference #{1 2 3} [1] #{3}) #{2}))
  (check (= (set/symmetric-difference #{1 2} #{2 3}) #{1 3}))
  (check (= [(set/subset? #{1} [1 2]) (set/subset? #{1 5} [1 2]) (set/superset? [1 2] #{})]
            [t nil t]))
  (check (= [(set/disjoint? #{1} #{2}) (set/disjoint? #{1} #{1})] [t nil]))
  (check (= (set/power-set [1 2]) #{#{} #{1} #{2} #{1 2}}))
  (check (= (count (set/power-set (range 10))) 1024))
  (check (= (set/subsets #{1 2 3} 2) #{#{1 2} #{1 3} #{2 3}}))
  (check (= [(set/subsets #{1} 0) (set/subsets #{1} 2) (count (set/subsets (range 10) 3))]
            [#{#{}} #{} 120]))
  (check (= [(set/subsets [1 1 2] 2) (set/subsets [1 1 2] 3)] [#{#{1 2}} #{}]))
  (check (= (set/product [1 2] [:a :b]) #{[1 :a] [1 :b] [2 :a] [2 :b]}))
  (check (= [(set/product) (set/product [1] [])] [#{[]} #{}]))
  (check (= (set/partition-by (mod _ 3) (range 7)) {0 #{0 3 6} 1 #{1 4} 2 #{2 5}}))
  (let ((calls (%box 0)))
    (set/partition-by (lambda (x) (%box-set! calls (inc (%unbox calls))) (mod x 2)) [1 2 3 4])
    (check (= (%unbox calls) 4))))

(deftest math-library
  (import math)
  (check (= [(math/even? -4) (math/odd? -3) (math/zero? 0.0) (math/pos? 1) (math/neg? 0)]
            [t t t t nil]))
  (check (= [(math/min 3 1 2) (math/max 3 1.5 2)] [1 3]))
  (check (= [(math/gcd 12 18 30) (math/gcd -4 6) (math/gcd) (math/lcm 4 6 10) (math/lcm 0 5)]
            [6 2 0 60 0]))
  (check (= (math/ext-gcd 240 46) [2 -9 47]))
  (check (= [(math/mod-inverse 3 11) (math/mod-inverse 2 4) (math/mod-inverse -3 11)] [4 nil 7]))
  (check (= [(math/mod-mul -1 1 7) (math/mod-mul 9223372036854775806 9223372036854775806 9223372036854775807)]
            [6 1]))
  (check (= (math/mod-exp 2 9223372036854775806 9223372036854775783) 16777216))
  (check (= [(math/mod-exp 5 0 1) (math/mod-exp -2 3 5)] [0 2]))
  (check-error (math/mod-exp 2 -1 5))
  (check-error (math/mod-mul 2 3 0))
  (check (= [(math/crt [2 3] [3 5] [2 7]) (math/crt [1 4] [3 6]) (math/crt [1 4] [2 6]) (math/crt)]
            [[23 105] [9 12] nil [0 1]]))
  (check (= [(math/factorial 0) (math/factorial 20)] [1 2432902008176640000]))
  (check (= (math/factorial 25) 15511210043330985984000000))
  (check (= (math/binomial 100 50) 100891344545564193334812497256))
  (check (= (math/isqrt (pow 10 41)) 316227766016837933199))
  (check (= (math/mod-exp 3 (pow 10 30) (- (pow 2 89) 1)) 599468838281692422919200473))
  (check (= (math/mod-mul (pow 2 70) (pow 3 50) 1000000007) 472798732))
  (check (= (math/gcd (math/factorial 30) (pow 2 100)) 67108864))
  (check (= [(math/prime? (- (pow 2 89) 1)) (math/prime? (+ (pow 2 89) 1))] [t nil]))
  (check (= (math/crt [2 (pow 10 20)] [3 (+ (pow 10 20) 1)])
            [10000000000000000000000000000000000000002 10000000000000000000100000000000000000000]))
  (check (= [(math/binomial 5 2) (math/binomial 5 7) (math/binomial 66 33)]
            [10 0 7219428434016265740]))
  (check (= [(math/isqrt 0) (math/isqrt 99) (math/isqrt 100) (math/isqrt 9223372036854775807)]
            [0 9 10 3037000499]))
  (check-error (math/isqrt -1))
  (check (= [(math/prime-factors 1) (math/prime-factors 360) (math/prime-factors 97)]
            [[] [2 2 2 3 3 5] [97]]))
  (check (= [(math/divisors 1) (math/divisors 36) (math/totient 1) (math/totient 36)]
            [[1] [1 2 3 4 6 9 12 18 36] 1 12]))
  (check (= (filter math/prime? (range 50)) '(2 3 5 7 11 13 17 19 23 29 31 37 41 43 47)))
  (check (= [(math/prime? 3215031751) (math/prime? 9223372036854775783) (math/prime? 561)]
            [nil t nil])))

(deftest mixed-order-and-edge-cases
  (let ((big (pow 2 70)) (sorted (list (- big) 0 1.5 big "a" [1])))
    (check (= (seq/sort (reverse sorted)) sorted))
    (check (= [(compare "a" big) (compare (- big) "a")] [1 -1])))
  (check (= (eval '(do (import set) (set/subsets #{1} -1))) #{}))
  (check (= (str (- (/ 0.0 0))) "nan")))

(deftest mapcat-on-sets
  (check (= (seq/mapcat (lambda (_) [1]) #{1 2 3}) '(1 1 1))))
