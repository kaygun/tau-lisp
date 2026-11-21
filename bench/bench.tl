; Representative interpreter microbenchmarks. Run with `make bench`.
(import (elapsed :from time) regex seq)

(defun bench (label work)
  (let (([_ t1] (elapsed work))
        ([_ t2] (elapsed work))
        ([result t3] (elapsed work)))
    (println (format "~a: ~,3f s median of 3  result ~a"
                     label ((seq/sort [t1 t2 t3]) 1) result))))

(defun fib (n) (if (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))
(defun deep (n) (if (= n 0) 0 (+ 1 (deep (- n 1)))))

(bench "recursive fib(25)" (lambda () (fib 25)))
(bench "tail loop (2M iterations)"
       (lambda () (loop ((i 0) (acc 0))
                   (if (= i 2000000) acc (recur (+ i 1) (+ acc i))))))
(bench "nested calls (60K depth total)"
       (lambda () (loop ((k 0) (sum 0))
                   (if (= k 200) sum (recur (+ k 1) (+ sum (deep 300)))))))
(bench "persistent vector build (20K)"
       (lambda () (count (foldl conj [] (range 20000)))))
(bench "persistent map build (20K)"
       (lambda () (count (foldl (lambda (m i) (assoc m i (* i i))) {} (range 20000)))))
(bench "map/filter/fold pipeline (300K input)"
       (lambda () (foldl + 0 (map (lambda (x) (* x 2))
                                  (filter (lambda (x) (= 0 (mod x 3)))
                                          (range 300000))))))

(def members (foldl conj #{} (range 5000)))
(bench "set lookup (20K queries)"
       (lambda () (count (filter (lambda (x) (contains? members x)) (range 20000)))))
(def sort-input (reverse (range 10000)))
(bench "stable sort (10K values)" (lambda () (count (seq/sort sort-input))))

; Keep input generation outside the timed expression to isolate replacement.
(def regex-input (apply str (map (lambda (_) "item=123; ") (range 5000))))
(bench "regex replace (5K matches)"
       (lambda () (count (regex/replace "[0-9]+" regex-input "value"))))

; Big integers: 3000! has 9131 digits, so most products here go through GMP.
(bench "big integer factorial (3000!)"
       (lambda () (count (str (foldl * 1 (range 1 3001))))))
