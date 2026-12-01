; Error unit tests: the messages the reader, the evaluator and format raise.
; Loaded by tests/unit.tl. Reader input goes through a scratch file in build/.
(import (deftest check check-error :from test) (spit :from io)
        (message :from unit.support))

(defun read-text (text)                                  ; the forms in text, or the error
  (spit "build/reader-unit.tl" text)
  (try (read-file "build/reader-unit.tl") (catch e e)))
(defun eval-error (form) (message (lambda () (eval form))))

(deftest reader-errors
  (check (= (read-text "(1 2") "unexpected end of input"))
  (check (= (read-text ")") "unexpected ')' on line 1"))
  (check (= (read-text "(1\n2\n]") "mismatched ']' on line 3"))
  (check (= (read-text "[1 2)") "mismatched ')' on line 1"))
  (check (= (read-text "(1 . 2 3)") "bad dotted list on line 1"))
  (check (= (read-text "(. 1)") "bad dotted list on line 1"))
  (check (= (read-text "(a . )") "unexpected ')' on line 1"))
  (check (= (read-text "#q") "unknown dispatch after '#' on line 1"))
  (check (= (read-text "\"abc") "unterminated string"))
  (check (= (read-text "\"\\") "unterminated string"))
  (check (= (read-text "'") "unexpected end of input"))
  (check (= (read-text "`") "unexpected end of input"))
  (check (= (read-text ",") "unexpected end of input"))
  (check (= (read-text ",@") "unexpected end of input"))
  (check (= (read-text "1.2.3") "malformed number: 1.2.3"))
  (check (= (read-text "123abc") "malformed number: 123abc"))
  (check (= (read-text "{:a}") "a map needs an even number of keys and values"))
  (check (= (message (lambda () (read-file "build/no-such-file.tl"))) "read-file: cannot open build/no-such-file.tl")))

(deftest reader-accepts
  (check (= (read-text "") nil))
  (check (= (read-text "(1 . 2) '(a . (b c)) ; comment") '((1 . 2) '(a b c))))
  (check (= (read-text "#{1 #{2}} {:k [1 {:j 2}]}") '(#{1 #{2}} {:k [1 {:j 2}]})))
  (check (= (read-text "\"a\\n\\t\\\"\\\\\"") (list "a\n\t\"\\")))
  (check (= (read-text "-0.25 1e3 +7 123456789012345678901234567890")
            '(-0.25 1000.0 7 123456789012345678901234567890))))

(deftest evaluator-errors
  (check (= (eval-error '(undefined-thing)) "unbound symbol: undefined-thing"))
  (check (= (eval-error '(5 1)) "not a function: 5"))
  (check (= (eval-error '((lambda (a) a)))
            "bad call to anonymous: arguments nil do not match parameters (a)"))
  (check (= (eval-error '((lambda f (a) a) 1 2))
            "bad call to f: arguments (1 2) do not match parameters (a)"))
  (check (= (eval-error '(let ((x)) x)) "binding must be (pattern expr)"))
  (check (= (eval-error '(let (x 1) x)) "binding must be (pattern expr)"))
  (check (= (eval-error '(match 5 (4 :no))) "no match clause for 5"))
  (check (= (eval-error '(def 5 1)) "def: name must be a symbol"))
  (check (= (eval-error '(def if 1)) "def: if is a special form and cannot be redefined"))
  (check (= (eval-error '((lambda (n) (+ 1 (recur 2))) 1)) "recur used outside tail position"))
  (check (= (eval-error '(let ((#{x} #{1})) x)) "set patterns are not supported"))
  (check (= (eval-error '([1 2])) "calling a collection needs a key"))
  (check (= (eval-error '(car 5)) "car: int is not a list"))
  (defmacro two-args (a b) a)
  (check (= (eval-error '(two-args 1)) "bad macro call to two-args"))
  (check (= (eval-error '(quote)) "quote: expected 1 argument"))
  (check (= (eval-error '(if)) "if: expected condition and then-branch"))
  (check (= (eval-error '(if t)) "if: expected condition and then-branch"))
  (check (= (eval-error '(let)) "let: expected bindings"))
  (check (= (eval-error '(lambda)) "lambda: expected parameters"))
  (check (= (eval-error '(lambda f)) "lambda: expected parameters"))
  (check (= (eval-error '(def)) "def: expected name and value"))
  (check (= (eval-error '(def a)) "def: expected name and value"))
  (check (= (eval-error '(match)) "match: expected expression"))
  (check (= (eval-error '(match 1 2)) "match: clause must be (pattern body...)"))
  (check (= (eval-error '((lambda f (n) (+ 1 (f n))) 0)) "maximum recursion depth exceeded")))

(deftest cond-clauses
  (check (= [(cond) (cond (1)) (cond (nil 1) (2 3 4)) (cond (nil 1) (else 2) (t 3))] [nil nil 4 2]))
  (check (= (eval-error '(cond (t 1) 5)) "cond: clause must be (test body...), got 5"))
  (check (= (eval (cons 'cond (foldr cons '((else :end)) (map (lambda (_) '(nil 1)) (range 5000)))))
            :end)))

(deftest pattern-errors
  (check (= (eval-error '(let (((a &) '(1))) a)) "& must be followed by exactly one pattern"))
  (check (= (eval-error '(let (((a & b c) '(1 2))) a)) "& must be followed by exactly one pattern"))
  (check (= (eval-error '(let (([a &] [1])) a)) "& must be followed by exactly one pattern"))
  (check (= (eval-error '(let (([a & b c] [1 2])) a)) "& must be followed by exactly one pattern"))
  (check-error (let (([a b] [1])) a))                    ; a let pattern that does not match
  (check-error (let (({:k v} {:j 1})) v)))

(deftest format-errors
  (check (= (message (lambda () (format 5))) "format: expected a control string, got int"))
  (check (= (message (lambda () (format "~q" 1))) "format: unknown directive ~q"))
  (check (= (message (lambda () (format "~a"))) "format: too few arguments for \"~a\""))
  (check (= (message (lambda () (format "~a" 1 2))) "format: too many arguments for \"~a\""))
  (check (= (message (lambda () (format "~d" 1.5))) "format: ~d needs an integer, got 1.5"))
  (check (= (message (lambda () (format "~f" "x"))) "format: ~f needs a number, got \"x\""))
  (check (= (message (lambda () (format "~,99999999999f" 1)))
            "format: the number of decimals must be from 0 to 1100"))
  (check (= (message (lambda () (format "~" 1))) "format: control string ends with ~")))

(deftest raised-values
  (check (= (message (lambda () (error "a" 1 :b))) "a1:b"))
  (check (= (message (lambda () (throw [1 2]))) [1 2]))
  (check (= (message (lambda () (throw nil))) nil))
  (check (= (try (try (throw 1) (catch e (throw (inc e)))) (catch e e)) 2))  ; rethrow
  (check (= (try (try (error "x") (finally :ignored)) (catch e e)) "x")))  ; finally passes it on

(deftest try-special-form
  (check (= (eval-error '(def try 1)) "def: try is a special form and cannot be redefined"))
  (check (= (eval-error '(try (error "x") (catch))) "try: catch needs a pattern for the error"))
  (check (= [(try) (try 1 2 3) (try :v (catch e e)) (try :v (finally :ignored))] [nil 3 :v :v]))
  ; recur in the body is not in tail position, with or without finally
  (check (= (eval-error '((lambda (n) (try (if (= n 0) :done (recur (dec n))) (catch e :caught))) 3))
            "recur used outside tail position"))
  (check (= (eval-error '((lambda (n) (try (recur 1) (finally nil))) 3)) "recur used outside tail position"))
  (check (= (try (loop ((i 0)) (if (< i 3) (recur (inc i)) i)) (catch e e)) 3))   ; a loop inside is fine
  ; the handler is in tail position: it can recur, in constant stack space
  (defun retry (n) (try (if (> n 0) (error "again") :ok) (catch _ (recur (dec n)))))
  (check (= (retry 1000000) :ok))
  ; a catch pattern that does not match lets the error through
  (check (= (try (try (throw {:code 1}) (catch {:code c} [:inner c])) (catch e [:outer e])) [:inner 1]))
  (check (= (try (try (throw "s") (catch {:code c} [:inner c])) (catch e [:outer e])) [:outer "s"]))
  (check (= (try (try (throw 1) (catch 2 :two)) (catch e [:outer e])) [:outer 1]))
  ; finally runs after a passed-through error and after a failing handler
  (defun log-finally (thunk)
    (let ((log (%box [])))
      [(try (thunk log) (catch e e)) (%unbox log)]))
  (check (= (log-finally (lambda (log) (try (throw 1) (catch 2 :two) (finally (%box-set! log [:fin])))))
            [1 [:fin]]))
  (check (= (try (try (throw :body) (finally (throw :cleanup))) (catch e e)) :cleanup))
  (check (= (try (%unwind-protect (lambda () (throw :body)) (lambda () (throw :cleanup))) (catch e e))
            :cleanup))
  (check (= (log-finally (lambda (log) (try (error "a") (catch _ (error "b")) (finally (%box-set! log [:fin])))))
            ["b" [:fin]])))

(deftest failed-imports-are-retried
  (spit "build/broken-unit.tl" "(def a 1) (error \"boom\")")
  (let ((load (lambda () (eval '(import build.broken-unit)))))
    (check (= [(message load) (message load)] ["boom" "boom"]))
    (spit "build/broken-unit.tl" "(def a 1)")
    (check (= (message load) nil)))
  (check (= (eval 'build.broken-unit/a) 1)))

(deftest long-and-dotted-module-code
  (spit "build/long-unit.tl" "(def xs (list " (apply str (map (lambda (i) (str i " ")) (range 3000))) "))"
        "(defun tail (x . more) more)")
  (eval '(import build.long-unit))
  (check (= (count (eval 'build.long-unit/xs)) 3000))
  (check (= (eval '(build.long-unit/tail 1 2 3)) '(2 3))))

(deftest macros-keep-program-data
  (let ((form (list 'list (list 'when t 5)))
        (expand (eval (list 'macro () (list 'quote form)))))
    (check (= (eval (list expand)) '(5)))
    (check (= form '(list (when t 5))))))

(deftest recur-outside-tail-position
  (map (lambda (form)
         (check (= (eval-error (list (list 'lambda '(n) form) 1))
                   "recur used outside tail position")))
       '((let ((x (recur 0))) 2) (do (recur 0) 2) (if (recur 0) 1 2) [(recur 0)]
         {:a (recur 0)} (match (recur 0) (_ 1)) (match 1 (_ :when (recur 0) 1))
         `(a ,(recur 0)) `(a ,@(recur 0)) ((recur 0)) (+ _ (recur 0))
         (try 1 (finally (recur 0)))))
  (check (= (eval-error '((lambda (n) (if (= n 0) :reentered (eval '(recur 0)))) 1))
            "recur used outside a function or loop")))

(deftest deep-and-large-values
  (let ((nest (lambda (n) (foldl (lambda (v _) [v]) nil (range n))))
        (deep (nest 20000))
        (limit "maximum value nesting depth exceeded"))
    (check (= (count (str (nest 9999))) 20001))
    (check (= (nest 9999) (nest 9999)))
    (map (lambda (thunk) (check (= (message thunk) limit)))
         [(lambda () (str deep)) (lambda () (format "~a" deep))
          (lambda () (= deep (nest 20000))) (lambda () (compare deep (nest 20000)))
          (lambda () (conj #{} deep)) (lambda () (hash-map deep 1))
          (lambda () (eval (foldl (lambda (v _) (list 'quote v)) 1 (range 20000))))])
    (check (= (str (nest 2)) "[[nil]]")))  ; the depth count recovers after an error
  (check (= (count (eval (cons 'list (range 100000)))) 100000))
  (check-error (pow 2 1000000000000000000))
  (check-error (pow (pow 2 70) 1000000000000)))
