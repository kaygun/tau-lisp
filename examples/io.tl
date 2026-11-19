; Files and child processes. Pass an optional path prefix to avoid sharing the
; default scratch files with another run: ./tau examples/io.tl /tmp/my-run
(import (with-open with-process read-line read-lines read-all write-line
                    read write-bytes close errors slurp spit run :from io)
        io)

(def prefix (if args (car args) "build/tau-io-example"))
(def input (str prefix ".txt"))
(def copy (str prefix ".copy"))
(def bytes (str prefix ".bin"))

; Read and write streams close automatically, including when an error is caught.
(spit input "apples\nbananas\ncherries\n")
(with-open ((in input) (out copy :write))
  (loop ((line-no 1))
    (let ((line (read-line in)))
      (when line
        (write-line out line-no ". " line)
        (recur (+ line-no 1))))))
(println (slurp copy))

; A vector command runs directly; a string command runs through the shell.
(println (with-process (p ["printf" "one\ntwo\n"]) (read-lines p)))
(println (run "printf 'b\\na\\nc\\n' | sort"))

; Separate stderr from a process's output.
(println (with-process (p "printf done; printf warning >&2" :stderr :separate)
           [(read-all p) (errors p)]))
(println "exit status:" (with-process (p "cat >/dev/null" :write)
                            (write-line p "input") (close p)))

; Binary streams move byte vectors instead of text.
(with-open ((out bytes :write :binary)) (write-bytes out [0 1 127 128 255]))
(println (with-open ((in bytes :binary)) [(read in 2) (read in)]))

; Streams still close if their body raises an error.
(println (try (with-open ((in (str prefix ".missing"))) (read-line in))
              (catch e (str "caught: " e))))
(write-line io/stdout "standard output is also a stream")
