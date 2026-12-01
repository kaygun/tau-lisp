; string: basic string functions.
;   (import string)  or  (import (split strip upper :from string))
;
; Strings are byte strings: lower and upper change ASCII letters only, and
; indices count bytes. format, for building strings, is in the core and needs
; no import.

(def split %str-split)                                   ; (split s [sep]): on whitespace, or on sep
(defun strip (s & chars) (apply %str-strip s 3 chars))    ; whitespace (or chars) at both ends
(defun lstrip (s & chars) (apply %str-strip s 1 chars))
(defun rstrip (s & chars) (apply %str-strip s 2 chars))
(def lower %str-lower)
(def upper %str-upper)
(def replace %str-replace)                               ; (replace s old new): every occurrence
(def join %str-join)                                     ; (join sep xs): xs printed as by str
(def find %str-find)                                     ; (find s sub [start]): index of sub, or nil
(def starts-with? %str-starts-with?)
(def ends-with? %str-ends-with?)
(def substring %str-substring)                           ; (substring s start [end]); negative: from the end
(def chars %str-chars)                                   ; one-character strings
(def to-number %str-to-number)                           ; an int or float, or nil
(def bytes %str-bytes)                                   ; vector of unsigned bytes
(def from-bytes %str-from-bytes)                         ; nonzero bytes, optional [start end) for vectors
