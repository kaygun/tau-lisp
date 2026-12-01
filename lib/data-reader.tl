; Shared byte cursor helpers for text codecs. Positions are zero-based byte
; offsets internally and one-based byte columns in error messages.
(import string)

(def span %byte-span)

(defun push-run (input start end parts)
  (if (= start end) parts (cons (string/from-bytes input start end) parts)))

(defun fail (kind input position message)
  (loop ((i 0) (line 1) (column 1))
    (if (>= i position)
        (error (format "~a: line ~d, column ~d: ~a" kind line column message))
        (let ((b (get input i)))
          (cond
            ((= b 13) (recur (+ i (if (= (get input (+ i 1)) 10) 2 1)) (+ line 1) 1))
            ((= b 10) (recur (+ i 1) (+ line 1) 1))
            (else (recur (+ i 1) line (+ column 1))))))))
