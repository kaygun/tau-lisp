; regex: POSIX extended regular expressions, operating on byte strings.
; Captures from find are a vector: full match, then each capture group; an
; unmatched optional group is nil. replace inserts a literal replacement
; string globally (it does not interpret capture references).
;   (import regex) or (import (matches? find replace :from regex))

(def find %regex-find)                 ; (find pattern string), or nil
(def matches? %regex-matches?)         ; (matches? pattern string)
(def replace %regex-replace)           ; (replace pattern string replacement)
