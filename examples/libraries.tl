; Small practical examples for the random, time, regex, and seq libraries.
(import random time regex seq)

; Extract fields from a string, then normalize the identifier.
(def line "order=ab-2048; status=ready")
(println (regex/find "order=([a-z]+)-([0-9]+)" line))
(println (regex/replace "[0-9]+" line "<id>"))

; A fixed seed makes a run repeatable; omit seed! when fresh values are wanted.
(random/seed! 42)
(println (random/choice [:red :green :blue]) (random/shuffle [1 2 3 4 5]))

; elapsed returns the result and monotonic duration in seconds.
(let (([total seconds] (time/elapsed (lambda () (seq/sum (range 100000))))))
  (println (format "sum: ~d, elapsed: ~,3f s" total seconds)))
