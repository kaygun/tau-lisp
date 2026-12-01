; JSON values use maps with string keys, vectors, numbers, strings, t, nil
; (false), and :null. The parser and encoder work on UTF-8 text.
(import string data-reader)

(defun json-error (input i message) (data-reader/fail "json" input i message))

(defun whitespace (input i)
  (loop ((p i))
    (if (contains? #{32 9 10 13} (get input p)) (recur (+ p 1)) p)))

(defun hex-digit (b)
  (cond ((and b (<= 48 b 57)) (- b 48))
        ((and b (<= 65 b 70)) (- b 55))
        ((and b (<= 97 b 102)) (- b 87))))

(defun hex4 (input i)
  (loop ((p i) (value 0))
    (if (= p (+ i 4)) value
        (let ((digit (hex-digit (get input p))))
          (if digit (recur (+ p 1) (+ (* 16 value) digit))
              (json-error input p "expected four hexadecimal digits"))))))

(defun continuation (code) (+ 128 (mod code 64)))

(defun utf8-bytes (code)
  (cond
    ((< code 128) (list code))
    ((< code 2048) (list (+ 192 (quot code 64)) (continuation code)))
    ((< code 65536) (list (+ 224 (quot code 4096))
                         (continuation (quot code 64)) (continuation code)))
    (else (list (+ 240 (quot code 262144)) (continuation (quot code 4096))
                (continuation (quot code 64)) (continuation code)))))

(defun utf8-end (input i)
  (let ((lead (get input i))
        (width (cond ((<= 194 lead 223) 2)
                     ((<= 224 lead 239) 3)
                     ((<= 240 lead 244) 4)
                     (else (json-error input i "invalid UTF-8 leading byte"))))
        (low (cond ((= lead 224) 160) ((= lead 240) 144) (else 128)))
        (high (cond ((= lead 237) 159) ((= lead 244) 143) (else 191))))
    (loop ((p (+ i 1)) (minimum low) (maximum high))
      (if (= p (+ i width)) p
          (let ((b (get input p)))
            (if (and b (<= minimum b maximum))
                (recur (+ p 1) 128 191)
                (json-error input p "invalid UTF-8 continuation byte")))))))

(defun escaped-unicode (input i)
  (let ((first (hex4 input i)) (end (+ i 4)))
    (cond
      ((= first 0) (json-error input i "Tau strings cannot represent U+0000"))
      ((<= 56320 first 57343) (json-error input i "unexpected low surrogate"))
      ((<= 55296 first 56319)
       (unless (and (= (get input end) 92) (= (get input (+ end 1)) 117))
         (json-error input end "expected a low surrogate"))
       (let ((second (hex4 input (+ end 2))))
         (unless (<= 56320 second 57343)
           (json-error input (+ end 2) "invalid low surrogate"))
         [(utf8-bytes (+ 65536 (* 1024 (- first 55296)) (- second 56320))) (+ end 6)]))
      (else [(utf8-bytes first) end]))))

(def escapes {34 34 92 92 47 47 98 8 102 12 110 10 114 13 116 9})

(defun string-run-end (input start)
  ; Quoting, escaping and controls are handled by the caller. Validate UTF-8
  ; here so both the reader and writer can copy the whole ordinary run at once.
  (loop ((i start))
    (let ((b (get input i)))
      (cond ((or (not b) (< b 32) (= b 34) (= b 92)) i)
            ((< b 128) (recur (+ i 1)))
            (else (recur (utf8-end input i)))))))

(defun push-run (input start end parts)
  (if (= start end) parts (cons (string/from-bytes input start end) parts)))

(defun read-string (input start)
  (loop ((i (+ start 1)) (out nil))
    (let ((end (string-run-end input i))
          (b (get input end))
          (parts (push-run input i end out)))
      (cond
        ((not b) (json-error input end "unterminated string"))
        ((= b 34) [(string/join "" (reverse parts)) (+ end 1)])
        ((< b 32) (json-error input end "unescaped control byte"))
        (else
         (let ((code (get input (+ end 1))) (decoded (get escapes code)))
           (cond
             (decoded (recur (+ end 2) (cons (string/from-bytes [decoded]) parts)))
             ((= code 117)
              (let (([bytes next] (escaped-unicode input (+ end 2))))
                (recur next (cons (string/from-bytes bytes) parts))))
             (else (json-error input (+ end 1) "invalid string escape")))))))))

(defun digit? (b) (and b (<= 48 b 57)))

(defun digits (input start)
  (unless (digit? (get input start)) (json-error input start "expected digit"))
  (loop ((i (+ start 1)))
    (if (digit? (get input i)) (recur (+ i 1)) i)))

(defun finite? (number)
  ; Finite IEEE doubles subtract from themselves to zero.
  (or (= (type number) :int) (== (- number number) 0)))

(defun read-number (input start)
  (let ((i (if (= (get input start) 45) (+ start 1) start))
        (integer-end (if (= (get input i) 48) (+ i 1) (digits input i)))
        (fraction-end (if (= (get input integer-end) 46)
                          (digits input (+ integer-end 1)) integer-end))
        (end (if (contains? #{69 101} (get input fraction-end))
                 (let ((exp (+ fraction-end 1)))
                   (digits input (if (contains? #{43 45} (get input exp)) (+ exp 1) exp)))
                 fraction-end))
        (value (string/to-number (string/from-bytes input start end))))
    (unless (and value (finite? value)) (json-error input start "number out of range"))
    [value end]))

(defun literal (input start bytes value)
  (loop ((i start) (rest bytes))
    (cond ((not rest) [value i])
          ((= (get input i) (car rest)) (recur (+ i 1) (cdr rest)))
          (else (json-error input i "invalid literal")))))

(defun read-array (input start depth)
  (let ((first (whitespace input (+ start 1))))
    (if (= (get input first) 93) [[] (+ first 1)]
        (loop ((i first) (out []))
          (let (([value next] (read-value input i depth))
                (end (whitespace input next))
                (items (conj out value)))
            (cond ((= (get input end) 93) [items (+ end 1)])
                  ((= (get input end) 44) (recur (whitespace input (+ end 1)) items))
                  (else (json-error input end "expected comma or closing bracket"))))))))

(defun read-object (input start depth)
  (let ((first (whitespace input (+ start 1))))
    (if (= (get input first) 125) [{} (+ first 1)]
        (loop ((i first) (out {}))
          (unless (= (get input i) 34) (json-error input i "expected a quoted object key"))
          (let (([key next] (read-string input i)) (colon (whitespace input next)))
            (when (contains? out key) (json-error input i "duplicate object key"))
            (unless (= (get input colon) 58) (json-error input colon "expected colon"))
            (let (([value after] (read-value input (whitespace input (+ colon 1)) depth))
                  (end (whitespace input after))
                  (entries (assoc out key value)))
              (cond ((= (get input end) 125) [entries (+ end 1)])
                    ((= (get input end) 44) (recur (whitespace input (+ end 1)) entries))
                    (else (json-error input end "expected comma or closing brace")))))))))

(defun read-value (input i depth)
  (when (> depth 256) (json-error input i "nesting limit exceeded"))
  (let ((b (get input i)))
    (cond ((= b 34) (read-string input i))
          ((= b 91) (read-array input i (+ depth 1)))
          ((= b 123) (read-object input i (+ depth 1)))
          ((= b 116) (literal input i '(116 114 117 101) t))
          ((= b 102) (literal input i '(102 97 108 115 101) nil))
          ((= b 110) (literal input i '(110 117 108 108) :null))
          ((or (= b 45) (digit? b)) (read-number input i))
          (else (json-error input i "expected a JSON value")))))

(defun parse (source)
  (let ((input (string/bytes source))
        ([value next] (read-value input (whitespace input 0) 0))
        (end (whitespace input next)))
    (unless (= end (count input)) (json-error input end "trailing input"))
    value))

(def hex "0123456789abcdef")
(def escape-text {34 "\\\"" 92 "\\\\" 8 "\\b" 12 "\\f" 10 "\\n" 13 "\\r" 9 "\\t"})

(defun write-string (value out)
  (let ((input (string/bytes value)))
    (loop ((i 0) (parts (cons "\"" out)))
      (let ((end (string-run-end input i))
            (b (get input end))
            (out (push-run input i end parts)))
        (if (not b) (cons "\"" out)
            (let ((escape (get escape-text b)))
              (recur (+ end 1)
                     (cons (or escape
                               (let ((hi (quot b 16)) (lo (mod b 16)))
                                 (str "\\u00" (string/substring hex hi (+ hi 1))
                                               (string/substring hex lo (+ lo 1)))))
                           out))))))))

(defun write-array (values depth out)
  (loop ((remaining (seq values)) (parts (cons "[" out)) (separator nil))
    (if (not remaining) (cons "]" parts)
        (recur (cdr remaining)
               (write-value (car remaining) depth (if separator (cons "," parts) parts)) t))))

(defun write-object (values depth out)
  (loop ((remaining (seq values)) (parts (cons "{" out)) (separator nil))
    (if (not remaining) (cons "}" parts)
        (let (([key value] (car remaining)))
          (unless (string? key) (error "json: object keys must be strings"))
          (recur (cdr remaining)
                 (write-value value depth
                              (cons ":" (write-string key (if separator (cons "," parts) parts))))
                 t)))))

(defun write-value (value depth out)
  (when (> depth 256) (error "json: nesting limit exceeded"))
  (cond ((= value :null) (cons "null" out))
        ((= value nil) (cons "false" out))
        ((= value t) (cons "true" out))
        ((string? value) (write-string value out))
        ((number? value)
         (unless (finite? value) (error "json: cannot encode a nonfinite number"))
         (cons (str value) out))
        ((vector? value) (write-array value (+ depth 1) out))
        ((map? value) (write-object value (+ depth 1) out))
        (else (error "json: cannot encode value of type " (type value)))))

(defun encode (value) (string/join "" (reverse (write-value value 0 nil))))
