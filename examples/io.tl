; Files and processes with the io module. Scratch files go in /tmp.
(import (with-open with-process read-line read-all write-line read-lines close slurp spit run :from io) io)

; write a file, then copy it line by line with numbers; both files are closed
; when with-open finishes, even if the body raises an error
(spit "/tmp/tau-io-example.txt" "apples\nbananas\ncherries\n")
(with-open ((in "/tmp/tau-io-example.txt")
            (out "/tmp/tau-io-example.numbered" :write))
  (loop ((n 1))
    (let ((line (read-line in)))
      (when line
        (write-line out n ". " line)
        (recur (+ n 1))))))
(println (slurp "/tmp/tau-io-example.numbered"))

; a process's output as a stream: a vector of words runs without a shell
(println (with-process (p ["ls" "-1" "/"]) (count (read-lines p))) "entries in /")

; a string runs through sh -c, so pipes work; run returns the whole output
(println (run "printf 'b\\na\\nc\\n' | sort | tr '\\n' ' '"))

; write to a process's input with :write; close returns its exit status
(println "status:" (with-process (p "wc -l > /dev/null" :write)
                     (write-line p "one")
                     (close p)))

; streams are values; the standard ones are io/stdin, io/stdout, io/stderr
(write-line io/stdout "written to " io/stdout)

; stderr is merged into a process's output by default; :stderr :separate
; collects it instead, to read with errors
(import (errors read write-bytes :from io))
(println (run "echo done; echo warning >&2"))
(println (with-process (p "echo done; echo warning >&2" :stderr :separate)
           [(read-all p) (errors p)]))

; :binary streams read and write vectors of bytes
(with-open ((out "/tmp/tau-io-example.bin" :write :binary)) (write-bytes out [137 80 78 71]))
(println (with-open ((in "/tmp/tau-io-example.bin" :binary)) (read in)))

; errors can be caught; the stream is still closed
(println (try (with-open ((in "/no/such/file")) (read-line in))
              (catch e (str "caught: " e))))
