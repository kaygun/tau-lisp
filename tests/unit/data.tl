(import (deftest check check-error :from test) string json csv)

(def crlf (string/from-bytes [13 10]))

(defmacro reject-inputs (f & inputs)
  (cons 'do (map (lambda (input) (list check-error (list f input))) inputs)))

(deftest json-values
  (check (= (json/parse (str " \t" crlf " {\"a\":[true,false,null,{},[],0,-7,2.5e+2]} "))
            {"a" [t nil :null {} [] 0 -7 250.0]}))
  (check (= (json/parse "123456789012345678901234567890") 123456789012345678901234567890))
  (check (= (json/parse "\"\\u00e9\\ud83d\\ude00\"") "é😀"))
  (check (= (json/parse "\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"")
            (string/from-bytes [34 92 47 8 12 10 13 9])))
  (check (= (json/encode [nil :null t "" "é😀" {"a" 1}]) "[false,null,true,\"\",\"é😀\",{\"a\":1}]"))
  (check (= (json/encode (string/from-bytes [1 31])) "\"\\u0001\\u001f\""))
  (let ((value [{"x" [1.0 0.00001 nil :null "α"]} 9007199254740993]))
    (check (= (json/parse (json/encode value)) value))))

(deftest json-errors
  (reject-inputs json/parse
    "" "00" "-" "1." "1e+" "1e999" "false true" "[1,]"
    "{\"a\":1,\"\\u0061\":2}" "{\"a\" 2}"
    "\"\\u0000\"" "\"\\udc00\"" "\"\\ud800\\u0041\""
    "\"\\uZZZZ\"" "\"\n\""
    (string/from-bytes [34 192 128 34]) (string/from-bytes [34 237 160 128 34]))
  (reject-inputs json/encode
    (string/from-bytes [244 144 128 128]) {:not-a-string 1}
    '(1 2) (string/to-number "inf"))
  (check (= (try (json/parse (str "[" crlf "  ]x")) (catch message message))
            "json: line 2, column 4: trailing input")))

(deftest csv-records
  (check (= (csv/parse "") []))
  (check (= (csv/parse "\n") [[""]]))
  (check (= (csv/parse (str ",a," crlf "α,b,c\n")) [["" "a" ""] ["α" "b" "c"]]))
  (check (= (csv/parse (str "\"a,b\",\"say \"\"hi\"\"\",\"a" crlf "b\"" crlf))
            [["a,b" "say \"hi\"" (str "a" crlf "b")]]))
  (check (= (csv/parse "\"\",") [["" ""]]))
  (check (= (csv/parse-maps (str "name,id" crlf "Ada,00123\n\"a,b\",004"))
            [{"name" "Ada" "id" "00123"} {"name" "a,b" "id" "004"}]))
  (check (= (csv/parse-maps "a,b\n") []))
  (reject-inputs csv/parse
    "a\"b" "\"a" "\"a\" x" (str "a" (string/from-bytes [13]) "b"))
  (reject-inputs csv/parse-maps
    "a,a\n1,2" "a,b\n1")
  (check (= (try (csv/parse-maps (str "a,b" crlf "1")) (catch message message))
            "csv: line 2, column 1: row width does not match the header")))

(deftest byte-string-conversion
  (check (= (string/bytes "é") [195 169]))
  (check (= (string/from-bytes '(195 169)) "é"))
  (check (= (string/from-bytes []) ""))
  (check (= (string/from-bytes [65 195 169 90] 1 3) "é"))
  (check (= (string/from-bytes [65] 1) ""))
  (check-error (string/from-bytes [65] 0 2))
  (check-error (string/from-bytes [65] -1))
  (check-error (string/from-bytes [65] 1 0))
  (check-error (string/from-bytes '(65) 0 1))
  (check-error (string/from-bytes '(1 . 2)))
  (check-error (string/from-bytes [0]))
  (check-error (string/from-bytes [256]))
  (check-error (string/from-bytes ["a"])))
