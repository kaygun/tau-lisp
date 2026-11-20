; A module used by modules.tl. It reuses seq/sum as a private import.
(import ((sum total) :from seq))
(defun mean (xs) (/ (total xs) (count xs)))
(defun variance (xs)
  (let ((m (mean xs)))
    (mean (map (lambda (x) (* (- x m) (- x m))) xs))))
(defun stddev (xs) (sqrt (variance xs)))
(defmacro timed (label e)                ; template uses this module's helpers
  `(let ((r ,e)) (println ,label (mean [r r])) r))
