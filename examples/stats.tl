; A module used by modules.tl. Its names become stats/mean, stats/variance, ...
; and `sum` stays an internal helper unless someone imports it.
(defun sum (xs) (foldl + 0 xs))
(defun mean (xs) (/ (sum xs) (count xs)))
(defun variance (xs)
  (let ((m (mean xs)))
    (mean (map (lambda (x) (* (- x m) (- x m))) xs))))
(defun stddev (xs) (sqrt (variance xs)))
(defmacro timed (label e)                ; template uses this module's helpers
  `(let ((r ,e)) (println ,label (mean [r r])) r))
