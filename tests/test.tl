; Output tests: printed forms, modules, io, and uncaught errors, compared with
; expected.txt. Behavior that can be checked as values is in unit.tl.

; --- printing
(print '(1 2 3) [1 (+ 1 1) 3] #{1 2 2 3} {:a 1 :b (+ 1 1)} '(a . b) ''quoted)
(def x 5)
(print `(a ,x ,@(list 1 2)) `[v ,x ,@[7 8]] `{:k ,x} `#{,x 6})
(print "strings print readably" [1 "two"] "tab\tnewline\n")
(println "println prints raw:" "two" [1 "two"])
(print 1.5 -0.25 2.0 1e3 (/ 1 3) (sqrt 2) pi (float 7))
(def lx 5)
(print [1 2] [1 lx] [1 [lx]] {:a 1} {:a lx} #{:k "s" 1.5} #{'a} [nil t] `[1 ,lx] `{:k ,lx})
(closure tenx ((factor 10) (offset 1)))
(print tenx (extend-closure tenx {:factor 7}) + map (lambda (x) x) when)
(print (format "~s ~a" "q" "q") (str "a" 1 [2] :k))

; --- modules
(print (import mathx))
(print (mathx/square 4) (mathx/bump-square 2) (mathx/sq-of 3) mathx/answer mathx/data mathx/uses-map)
(print (map inc [1 2]))                    ; the core map, not mathx's
(import (square (bump-square bs) sq-of :from mathx) (geo.shapes g))
(print (square 5) (bs 1) (sq-of 6) (g/area 2) (g/area-via-alias 2) g/unit)
(import ((area circle-area) :from geo.shapes) (* :from mathx))
(print (circle-area 1) answer (helper 1))
(print geo.shapes/unit (= g/area geo.shapes/area))

; --- io: files, processes, cleanup on error (scratch files go in build/)
(import (with-open with-process read-line read-all write write-line read-lines close slurp spit run :from io))
(spit "build/io-test.txt" "alpha\nbeta\n")
(with-open ((in "build/io-test.txt") (out "build/io-copy.txt" :write))
  (write-line out "first: " (read-line in))
  (write out (count (read-lines in)) " more\n"))
(print (slurp "build/io-copy.txt"))
(print (with-process (p ["printf" "a\nb\n"]) (read-lines p)) (run "echo hi | tr a-z A-Z"))
(print (with-process (p "exit 3") (close p)) (with-process (p ["no-such-cmd-xyz"]) (close p)))
(print (try (error "bad " 1) (catch e e) (finally (print :finally))))
(import (read write-bytes errors :from io))
(print (run "echo out; echo err >&2")
       (with-process (p "echo out; echo err >&2" :stderr :separate) [(read-all p) (close p) (errors p)]))
(with-open ((b "build/bytes.bin" :write :binary)) (write-bytes b [0 1 127 128 255]))
(print (with-open ((b "build/bytes.bin" :binary)) [(read b 2) (read b) (read b)]))
(print (try (with-open ((b "build/bytes.bin" :binary)) (read-line b)) (catch e e)))

; core names stay intact for the library and modules when user code redefines them
(defun reverse (xs) :user-reverse)
(print (reverse [1 2]) (foldr cons nil [1 2]) (with-open ((s "build/io-test.txt")) (read-lines s)))
; an error inside with-open closes the stream before the error is caught
(def io-held nil)
(print (try (with-open ((s "build/io-test.txt")) (def io-held s) (error "io test error"))
            (catch e [e io-held])))

; last: an uncaught error stops the script (y is missing from the closure)
(closure tripler ((factor 3)))
(defun needs-y () (+ y 1))
(with-closure tripler (needs-y))
(print "not reached")
