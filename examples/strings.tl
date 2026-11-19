; Strings: format and the string module.
(import (split strip lower upper replace join starts-with? to-number :from string))

(def name "Ada")
(def langs ["Lisp" "C" "ML"])
(println (format "~a knows ~d languages: ~a" name (count langs) (join ", " langs)))
(println (format "~a in capitals is ~a; as data it prints as ~s" name (upper name) name))

; parse "key = value" lines into a map of numbers
(def config "  width = 80\n  height = 24\n  # comment\n  depth = x\n")
(def settings
  (foldl (lambda (m line)
           (let ((line (strip line)))
             (if (or (= line "") (starts-with? line "#"))
                 m
                 (let (((k v) (map strip (split line "="))))
                   (assoc m (lower k) (or (to-number v) v))))))
         {} (split config "\n")))
(println settings)
(println (format "area: ~d, aspect ratio ~,2f"
                 (* (get settings "width") (get settings "height"))
                 (/ (get settings "width") (float (get settings "height")))))

; a word count, threaded with ->
(println (-> "the cat and the hat"
             (split _)
             (foldl (lambda (m w) (assoc m w (+ 1 (get m w 0)))) {} _)
             (filter (lambda ([w n]) (> n 1)) _)))
(println (replace "2026-11-19" "-" "/"))
