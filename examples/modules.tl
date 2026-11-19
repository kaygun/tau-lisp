; Modules: (import clause ...). stats.tl sits next to this file.
(import (sum :from seq))

(import stats)                                    ; qualified: stats/mean, ...
(def xs [2 4 4 4 5 5 7 9])
(println (stats/mean xs) (stats/variance xs) (stats/stddev xs))

(import (stats s))                                ; module alias
(println (s/mean [1 2 3]))

(import (mean (stddev sd) timed :from stats))     ; names, with an alias
(println (mean xs) (sd xs))
(timed "mean of the pair:" (* 2 21))              ; macro expands to stats/mean

; use the standard library directly; stats/total stays private to stats
(println (sum [1 2 3]))
