; tau-lisp micro-benchmarks: run with `make bench`
(defun fib (n) (if (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))
(print :fib (fib 25))
(print :loop (loop ((i 0) (acc 0)) (if (= i 2000000) acc (recur (+ i 1) (+ acc i)))))
(defun deep (n) (if (= n 0) 0 (+ 1 (deep (- n 1)))))     ; long caller env
(print :deep (loop ((k 0) (s 0)) (if (= k 200) s (recur (+ k 1) (+ s (deep 300))))))
(print :vec-build (count (foldl conj [] (range 20000))))
(print :map-build (count (foldl (lambda (m i) (assoc m i (* i i))) {} (range 20000))))
(print :map-hof (foldl + 0 (map (lambda (x) (* x 2)) (filter (lambda (x) (= 0 (mod x 3))) (range 300000)))))
(def s (foldl conj #{} (range 5000)))
(print :set-lookup (count (filter (lambda (x) (contains? s x)) (range 20000))))
