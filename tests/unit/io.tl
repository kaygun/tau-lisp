; io unit tests: the stream primitives in prim_io.c, especially their errors.
; Loaded by tests/unit.tl. Scratch files go in build/.
(import (deftest check check-error :from test) io (starts-with? :from string)
        (message :from unit.support))

(def scratch "build/io-unit.txt")
(def scratch-bin "build/io-unit.bin")

(deftest io-stream-arguments
  (check (= (message (lambda () (io/read-line 5))) "read-line: expected a stream, got int"))
  (check (= (message (lambda () (io/close "x"))) "close: expected a stream, got string"))
  (io/spit scratch "one\ntwo\n")
  (def closed (io/open scratch))
  (io/close closed)
  (check (= (message (lambda () (io/read-line closed))) "read-line: stream build/io-unit.txt is closed"))
  (check-error (io/read-all closed))
  (check-error (io/write closed "x"))
  (check-error (io/flush closed))
  (check (= [(io/close closed) (io/close closed)] [0 0]))  ; closing again is fine
  (check (= (io/errors closed) "")))                         ; errors accepts a closed stream

(deftest io-text-and-binary-kinds
  (io/spit scratch "abc")
  (io/with-open ((s scratch))
    (check (= (message (lambda () (io/read s 1)))
              "read: build/io-unit.txt is a text stream; use read-line, read-lines, read-all and write"))
    (check-error (io/write-bytes s [1])))
  (io/with-open ((s scratch :binary))
    (check (= (message (lambda () (io/read-line s)))
              "read-line: build/io-unit.txt is a binary stream; use read and write-bytes"))
    (check-error (io/read-all s))
    (check-error (io/write s "x"))
    (check (io/binary? s)))
  (check (not (io/binary? 5))))

(deftest io-open-errors
  (check (= (message (lambda () (io/open "build/no/such/file")))
            "open: build/no/such/file: No such file or directory"))
  (check (= (message (lambda () (io/open "build" :write))) "open: build: Is a directory"))
  (check (= (message (lambda () (io/open scratch :sideways)))
            "open: mode must be :read, :write, :append or :update, got :sideways"))
  (check (= (message (lambda () (io/open scratch 5))) "open: unexpected option 5"))
  (check-error (io/open 5))
  (check-error (io/open scratch :stderr)))                    ; :stderr without a value

(deftest io-modes
  (io/spit scratch "a\n")
  (io/with-open ((s scratch :append)) (io/write-line s "b"))
  (check (= (io/slurp scratch) "a\nb\n"))
  (io/with-open ((s scratch :update)) (io/write s "X"))      ; overwrite in place
  (check (= (io/slurp scratch) "X\nb\n"))
  (io/with-open ((s scratch :read :text)) (check (= (io/read-lines s) '("X" "b"))))
  (io/spit scratch "")
  (io/with-open ((s scratch)) (check (= [(io/read-line s) (io/read-all s) (io/read-lines s)] [nil "" nil])))
  (io/spit scratch "no newline")
  (check (= (io/with-open ((s scratch)) [(io/read-line s) (io/read-line s)]) ["no newline" nil])))

(deftest io-read-counts
  (io/with-open ((out scratch-bin :write :binary)) (io/write-bytes out '(1 2 3)))
  (io/with-open ((s scratch-bin :binary))
    (check (= [(io/read s 0) (io/read s 2) (io/read s 5) (io/read s 1) (io/read s)] [[] [1 2] [3] nil nil])))
  (check (= (message (lambda () (io/with-open ((s scratch-bin :binary)) (io/read s -5))))
            "read: byte count must be non-negative, got -5"))
  (check-error (io/with-open ((s scratch-bin :binary)) (io/read s 1.5)))
  (check-error (io/with-open ((s scratch-bin :binary)) (io/read s (pow 2 70)))))

(deftest io-write-errors
  (io/with-open ((out scratch-bin :write :binary))
    (check (= (message (lambda () (io/write-bytes out [1 256]))) "write-bytes: 256 is not a byte (0-255)"))
    (check-error (io/write-bytes out [-1]))
    (check-error (io/write-bytes out ["a"]))
    (check-error (io/write-bytes out [(pow 2 70)]))
    (io/write-bytes out #{}))                                ; an empty collection writes nothing
  (check (= (io/with-open ((s scratch-bin :binary)) (io/read s)) [1]))   ; bytes before the bad one
  (io/with-open ((s scratch)) (check-error (io/write s "x"))) ; not open for writing
  (io/with-open ((s scratch :write)) (io/write s 5 :k nil))   ; write prints any value, as str does
  (check (= (io/slurp scratch) "5:knil")))

(deftest io-read-failures-and-format
  (io/with-open ((s "build"))                                 ; a directory opens but cannot be read
    (check (= (message (lambda () (io/read-line s))) "read-line: build: Is a directory"))
    (check (= (message (lambda () (io/read-all s))) "read-all: build: Is a directory")))
  (check (= (message (lambda () (read-file "build"))) "cannot read source: Is a directory"))
  (io/spit scratch "x")
  (io/with-open ((s scratch)) (check-error (format s "x")))
  (io/with-open ((s scratch-bin :write :binary)) (check-error (format s "x"))))

(deftest io-full-device
  ; /dev/full accepts writes into the buffer, then fails when they reach it
  (check (= (message (lambda () (io/spit "/dev/full" "x"))) "close: /dev/full: No space left on device"))
  (check (= (message (lambda () (io/with-open ((s "/dev/full" :write)) (io/write s "x") (io/flush s))))
            "flush: /dev/full: No space left on device"))
  (def s (io/open "/dev/full" :write))
  (io/write s "x")
  (check-error (io/close s))
  (check (= (io/close s) 0)))                                 ; the stream is closed regardless

(deftest io-spawn-errors
  (check (= (message (lambda () (io/spawn []))) "spawn: empty command"))
  (check (= (message (lambda () (io/spawn ["echo" 5]))) "spawn: command words must be strings"))
  (check (= (message (lambda () (io/spawn "true" :append))) "spawn: mode must be :read or :write, got :append"))
  (check (= (message (lambda () (io/spawn "cat" :write :stderr :merge)))
            "spawn: :stderr :merge needs :read; use :separate"))
  (check (= (message (lambda () (io/spawn "true" :stderr :loud)))
            "spawn: :stderr must be :merge, :separate or :inherit, got :loud"))
  (check-error (io/spawn 5)))

(deftest io-process-status
  (check (= (io/with-process (p "exit 3") (io/close p)) 3))
  (check (= (io/with-process (p ["true"]) (io/read-all p) [(io/close p) (io/close p)]) [0 0]))
  (check (= (io/with-process (p "kill -TERM $$") (io/close p)) 143))      ; 128 + SIGTERM
  ; a command that cannot be run: status 127 and a message on its stderr
  (check (= (io/with-process (p ["build/no-such-command"]) [(io/close p) (io/errors p)]) [127 ""]))
  (check (starts-with? (io/with-process (p ["build/no-such-command"]) (io/read-all p))
                       "build/no-such-command: "))
  (check (starts-with? (io/with-process (p ["build/no-such-command"] :stderr :separate)
                         (io/read-all p) (io/close p) (io/errors p))
                       "build/no-such-command: ")))

(deftest io-process-streams
  (check (= (io/with-process (p "printf out; printf err >&2") (io/read-all p)) "outerr"))  ; :merge
  (check (= (io/with-process (p "printf out; printf err >&2" :stderr :separate)
              [(io/read-all p) (do (io/close p) (io/errors p))])
            ["out" "err"]))
  (check (= (io/with-process (p "printf out") (io/errors p)) ""))   ; nothing separate to read
  (check (= (io/with-process (p "cat > build/io-unit.txt" :write) (io/write-line p "fed") (io/close p)) 0))
  (check (= (io/slurp scratch) "fed\n"))
  (check (= (io/with-process (p ["printf" "\\001\\002"] :binary) (io/read p)) [1 2]))
  (check (= (io/run "yes | head -2") "y\ny\n")))               ; children keep the default SIGPIPE

(deftest io-broken-pipe
  ; writing to a process that has exited raises an error instead of killing
  ; the interpreter; the exit status still reports how the process ended
  (def big-text (apply str (map (lambda (_) "0123456789abcdef") (range 20000))))
  (check (= (message (lambda () (io/with-process (p "true" :write) (io/write p big-text))))
            "write: true: Broken pipe"))
  (check (= (io/with-process (p "exit 4" :write) (io/close p)) 4)))

(deftest io-standard-streams
  (check (= (message (lambda () (io/close io/stdout))) "close: stdout is a standard stream and cannot be closed"))
  (check (not (io/binary? io/stdin)))
  (check (= (io/flush io/stdout) nil)))

(deftest io-cleanup-on-error
  ; with-open and with-process close their streams when the body raises
  (def held (try (io/with-open ((s scratch)) (throw s)) (catch s s)))
  (check-error (io/read-line held))                           ; closed
  (def proc (try (io/with-process (p "exit 5") (throw p)) (catch p p)))
  (check (= (io/close proc) 5))                               ; already waited for
  (check (= (message (lambda () (io/with-open ((a scratch) (b "build/no/such")) :body)))
            "open: build/no/such: No such file or directory")))
