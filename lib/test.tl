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

; The registry is state that deftest and the checks add to, so it is kept in
; boxes rather than redefined globals.
(def %tests (%box []))                                   ; [name function] in order
(def %failures (%box []))                                ; messages, for the running test
(def %checks (%box 0))

(defun %update (box f) (%box-set! box (f (%unbox box))))

(defmacro deftest (name & body)
  `(%register ',name (lambda () ,@body)))
(defun %register (name f) (%update %tests (conj _ [name f])) name)

(defun %fail (msg) (%update %failures (conj _ msg)) nil)
(defun %ok? (v) (%update %checks inc) v)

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
  (%box-set! %failures [])
  (let ((err (try (f) nil (catch e (list e)))))
    (when err (%fail (format "error: ~a" (car err))))
    (if (= (%unbox %failures) [])
        (do (println (format "  ok    ~a" name)) 0)
        (do (println (format "  FAIL  ~a" name))
            (map (lambda (m) (println (format "      ~a" m))) (%unbox %failures))
            1))))

(defun run-tests ()
  (%box-set! %checks 0)
  (let ((tests (%unbox %tests))
        (failed (foldl (lambda (n test) (+ n (%run1 test))) 0 tests)))
    (println (format "~d tests, ~d checks, ~d failed" (count tests) (%unbox %checks) failed))
    (%box-set! %tests [])
    (when (> failed 0) (error failed " test(s) failed"))
    failed))
