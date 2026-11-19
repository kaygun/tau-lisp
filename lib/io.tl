; io: files, devices, pipes and processes as streams.
;   (import io)  or  (import (with-open with-process read-line ... :from io))
;
; A stream is opened on a file or device path, or on a child process. It is a
; text stream (read-line, read-lines, read-all, write, write-line) or, with
; the :binary option, a byte stream (read, write-bytes), whose data are
; vectors of byte values 0-255. Streams opened by with-open and with-process
; are closed when the body finishes, including when it raises an error; others
; are closed by close, or when they are garbage collected.

(def stdin %io-stdin)
(def stdout %io-stdout)
(def stderr %io-stderr)

; (open path [mode] [:binary]) with mode :read (default) :write :append :update
(defun open (path & options) (apply %io-open path options))
; (spawn cmd [mode] [:binary] [:stderr how]): cmd is a string run by sh -c, or
; a vector of words run directly. Mode :read (default) reads its output, :write
; feeds its input. stderr is :merge (into the output stream; the default for
; :read), :separate (collected; read with errors; the default for :write), or
; :inherit (left on the terminal).
(defun spawn (cmd & options) (apply %io-spawn cmd options))
(defun close (s) (%io-close s))                          ; a process's exit status; 0 for files
(defun binary? (s) (%io-binary? s))
(defun flush (s) (%io-flush s))
(defun errors (p) (%io-errors p))                        ; a process's separate stderr, so far

; text streams
(defun read-line (s) (%io-read-line s))                  ; the next line, or nil at the end
(defun read-all (s) (%io-read-all s))                    ; the rest of the stream as a string
(defun read-lines (s)                                    ; the remaining lines, as a list
  (loop ((acc nil))
    (let ((l (read-line s)))
      (if l (recur (cons l acc)) (reverse acc)))))
(defun write (s & xs) (%io-write s (apply str xs)))      ; xs printed as by str
(defun write-line (s & xs) (%io-write s (str (apply str xs) "\n")))

; byte streams
(defun read (s & n) (apply %io-read s n))                ; up to n bytes (default all), or nil at the end
(defun write-bytes (s bytes) (%io-write-bytes s bytes))

; (with-open ((name path option ...) ...) body...) binds each name to an open
; stream, runs body, and closes the streams in reverse order, even on error.
(defmacro with-open (bindings & body)
  (foldr (lambda (b inner)
           (let (((name & args) b))
             `(let ((,name (open ,@args)))
                (unwind-protect (lambda () ,inner) (lambda () (close ,name))))))
         `(do ,@body) bindings))

; (with-process (name cmd option ...) body...) starts cmd with name bound to a
; stream reading its output (or, with :write, feeding its input). After body
; the stream is closed and the process waited for; (close name) inside body
; returns its exit status.
(defmacro with-process (binding & body)
  (let (((name & args) binding))
    `(let ((,name (spawn ,@args)))
       (unwind-protect (lambda () ,@body) (lambda () (close ,name))))))

; conveniences
(defun slurp (path) (with-open ((s path)) (read-all s)))
(defun spit (path & xs) (with-open ((s path :write)) (apply write s xs)))
(defun run (cmd) (with-process (p cmd) (read-all p)))   ; a command's output (and stderr)
