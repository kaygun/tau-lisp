; string: basic string functions.
;   (import string)  or  (import (split strip upper :from string))
;
; Strings are byte strings: lower and upper change ASCII letters only, and
; indices count bytes. format, for building strings, is in the core and needs
; no import.

(defun split (s & sep) (apply %str-split s sep))          ; on whitespace, or on sep
(defun strip (s & chars) (apply %str-strip s 3 chars))    ; whitespace (or chars) at both ends
(defun lstrip (s & chars) (apply %str-strip s 1 chars))
(defun rstrip (s & chars) (apply %str-strip s 2 chars))
(defun lower (s) (%str-lower s))
(defun upper (s) (%str-upper s))
(defun replace (s old new) (%str-replace s old new))      ; every occurrence
(defun join (sep xs) (%str-join sep xs))                  ; xs printed as by str, sep between
(defun find (s sub & start) (apply %str-find s sub start)) ; index of sub, or nil
(defun starts-with? (s prefix) (%str-affix s prefix 1))
(defun ends-with? (s suffix) (%str-affix s suffix 2))
(defun substring (s start & end) (apply %str-substring s start end)) ; negative: from the end
(defun chars (s) (%str-chars s))                          ; one-character strings
(defun to-number (s) (%str-to-number s))                  ; an int or float, or nil
