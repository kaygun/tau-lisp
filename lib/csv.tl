; CSV records are vectors of strings. parse-maps uses the first record as
; header names and requires equal record widths and unique headers.
(import string data-reader)

(defun csv-error (input i message) (data-reader/fail "csv" input i message))

(defun quoted (input start)
  (loop ((i (+ start 1)) (out nil))
    (let ((end (data-reader/span input i 1 255 "\"")))
      (cond
        ((= end (count input)) (csv-error input start "unterminated quoted field"))
        ((= (get input (+ end 1)) 34)
         (recur (+ end 2) (cons "\"" (data-reader/push-run input i end out))))
        (else
         [(if out (string/join "" (reverse (data-reader/push-run input i end out)))
                  (string/from-bytes input i end))
          (+ end 1)])))))

(def unquoted-delimiters (string/from-bytes [34 44 10 13]))

(defun unquoted (input start)
  (let ((end (data-reader/span input start 1 255 unquoted-delimiters)))
    (when (= (get input end) 34) (csv-error input end "quote in an unquoted field"))
    [(string/from-bytes input start end) end]))

(defun row (input start)
  (loop ((i start) (fields []))
    (let (([value end] (if (= (get input i) 34) (quoted input i) (unquoted input i)))
          (b (get input end))
          (out (conj fields value)))
      (cond
        ((not b) [out end])
        ((= b 44) (recur (+ end 1) out))
        ((= b 10) [out (+ end 1)])
        ((and (= b 13) (= (get input (+ end 1)) 10)) [out (+ end 2)])
        (else (csv-error input end "expected comma, line ending, or end of input"))))))

(defun row-map (input offset headers fields)
  (let ((width (count headers)))
    (unless (= width (count fields))
      (csv-error input offset "row width does not match the header"))
    (loop ((i 0) (out {}))
      (if (= i width) out
          (recur (+ i 1) (assoc out (get headers i) (get fields i)))))))

(defun rows (input start headers)
  (let ((end (count input)))
    (loop ((i start) (out []))
      (if (= i end) out
          (let (([fields next] (row input i)))
            (recur next (conj out (if headers (row-map input i headers fields) fields))))))))

(defun parse (source) (rows (string/bytes source) 0 nil))

(defun parse-maps (source)
  (let ((input (string/bytes source)) (end (count input)))
    (if (= end 0) []
        (let (([headers start] (row input 0)))
          (unless (= (count headers) (count (into #{} headers)))
            (csv-error input 0 "duplicate header"))
          (rows input start headers)))))
