; test module in a package directory; imports from another module
(import (square :from mathx) (mathx m))
(defun area (r) (* 3 (square r)))
(defun area-via-alias (r) (* 3 (m/square r)))
(def unit (area 1))
