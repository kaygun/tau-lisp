; time: wall-clock and monotonic time, in seconds.
;   (import time) or (import (now monotonic sleep :from time))

(def now %time-now)                    ; Unix time as seconds since the epoch
(def monotonic %time-monotonic)        ; monotonic clock, suitable for durations
(def sleep %time-sleep)                ; (sleep seconds)

(defun elapsed (f)
  (let ((start (monotonic)) (value (f)))
    [value (- (monotonic) start)]))
