; Helpers shared by the unit test modules.
(defun message (thunk) (try (thunk) nil (catch e e)))     ; the error raised, or nil
