; CSV records are vectors of strings. parse-maps uses the first record as
; header names and requires equal record widths and unique headers.
(import string data-reader)

(defun csv-error (input i message) (data-reader/fail "csv" input i message))

(defun quoted (input start)
  (loop ((i (+ start 1)) (out nil))
    (let ((b (get input i)))
      (cond
        ((not b) (csv-error input start "unterminated quoted field"))
        ((not (= b 34)) (recur (+ i 1) (cons b out)))
        ((= (get input (+ i 1)) 34) (recur (+ i 2) (cons 34 out)))
        (else [(string/from-bytes (reverse out)) (+ i 1)])))))

(defun unquoted (input start)
  (loop ((i start))
    (let ((b (get input i)))
      (cond
        ((or (not b) (contains? #{44 10 13} b))
         [(string/from-bytes input start i) i])
        ((= b 34) (csv-error input i "quote in an unquoted field"))
        (else (recur (+ i 1)))))))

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

(defun parse (source)
  (let ((input (string/bytes source)) (end (count input)))
    (loop ((i 0) (rows []))
      (if (= i end) rows
          (let (([fields next] (row input i)))
            (recur next (conj rows fields)))))))

(defun row-map (input offset headers fields)
  (unless (= (count headers) (count fields))
    (csv-error input offset "row width does not match the header"))
  (loop ((i 0) (out {}))
    (if (= i (count headers)) out
        (recur (+ i 1) (assoc out (get headers i) (get fields i))))))

(defun parse-maps (source)
  (let ((input (string/bytes source)) (end (count input)))
    (if (= end 0) []
        (let (([headers start] (row input 0)))
          (unless (= (count headers) (count (into #{} headers)))
            (csv-error input 0 "duplicate header"))
          (loop ((i start) (rows []))
            (if (= i end) rows
                (let (([fields next] (row input i)))
                  (recur next (conj rows (row-map input i headers fields))))))))))
