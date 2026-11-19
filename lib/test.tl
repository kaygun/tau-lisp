; test: unit tests.
;   (import (deftest check check-error run-tests :from test))
;
;   (deftest arithmetic
;     (check (= (+ 1 2) 3))
;     (check-error (car 5)))
;   (run-tests)
;
; A failing check is reported with its expression and, when it is a function
; call, the values of its arguments: (= (f 1) 3) shows (= 2 3). Checks after a
; failure still run; an error ends the test and is reported. run-tests prints
; one line per test and a summary, and raises an error if anything failed, so
; a script stops with a non-zero exit status.

(def %tests [])                                          ; [name function] in order
(def %failures [])                                       ; messages, for the running test
(def %checks 0)

(defmacro deftest (name & body)
  `(%register ',name (lambda () ,@body)))
(defun %register (name f) (def %tests (conj %tests [name f])) name)

(defun %fail (msg) (def %failures (conj %failures msg)) nil)
(defun %ok? (v) (def %checks (inc %checks)) v)

; (check expr): expr must be true. For a call of a global function, the
; arguments are evaluated once and shown on failure.
(defmacro check (expr)
  (if (and (list? expr) (symbol? (car expr)) (fn? (try (eval (car expr)) (catch _ nil))))
      (let (((f & args) expr))
        `(let ((%args (list ,@args)))
           (if (%ok? (apply ,f %args))
               t
               (%fail (format "~s~%      got ~s" ',expr (cons ',f %args))))))
      `(if (%ok? ,expr) t (%fail (format "~s~%      was ~s" ',expr nil)))))

; (check-error expr): evaluating expr must raise an error
(defmacro check-error (expr)
  `(if (%ok? (try ,expr nil (catch _ t)))
       t
       (%fail (format "~s~%      raised no error" ',expr))))

(defun %run1 ([name f])
  (def %failures [])
  (let ((err (try (f) nil (catch e (list e)))))
    (when err (%fail (format "error: ~a" (car err))))
    (if (= %failures [])
        (do (println (format "  ok    ~a" name)) 0)
        (do (println (format "  FAIL  ~a" name))
            (map (lambda (m) (println (format "      ~a" m))) %failures)
            1))))

(defun run-tests ()
  (def %checks 0)
  (let ((failed (foldl + 0 (map %run1 %tests))))
    (println (format "~d tests, ~d checks, ~d failed" (count %tests) %checks failed))
    (def %tests [])
    (when (> failed 0) (error failed " test(s) failed"))
    failed))
