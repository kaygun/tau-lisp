; test module: helpers, a constant, and macros whose templates use the module
(defun square (x) (* x x))
(defun helper (x) (+ x 1))
(defun bump-square (x) (square (helper x)))
(def answer 42)
(defmacro sq-of (e) `(square ,e))          ; expands to mathx/square anywhere
(def data '(square helper))                ; quoted data is not renamed
(defun map (f xs) :module-map)             ; hides the core map inside this module only
(def uses-map (map inc [1]))
(defun-mem tri (n) (if (= n 0) 0 (+ n (tri (dec n)))))   ; defun-mem names are module names too
