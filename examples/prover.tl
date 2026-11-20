; prover.tl: a natural-deduction prover for classical propositional logic,
; translated from prover.py. It searches for a sequent proof, turns it into a
; Fitch-style proof, checks that proof, and prints it.
;
;   ./tau examples/prover.tl examples/prover-example.nd
;
; The problem file lists premises, one per line, then a line of five or more
; hyphens, then the conclusion.
;
; Formulas are vectors: [:bot], [:pred "A"], [:not f], and [op l r] with op one
; of :and :or :imp :iff. They compare structurally, so they work as map keys
; and set elements.

(import (slurp :from io) (take drop any? find-first :from seq) regex string)

; ============================================================================
; Formulas
; ============================================================================

(def bot [:bot])
(defun neg (f) [:not f])
(defun kind (f) (get f 0))

(def op-sym {:and "∧" :or "∨" :imp "→" :iff "↔"})
(defun fstr* (f)
  (match f
    ([:bot] "⊥")
    ([:pred n] n)
    ([:not g] (str "¬" (fstr* g)))
    ([op l r] (str "(" (fstr* l) " " (get op-sym op) " " (fstr* r) ")"))))
(defun fstr (f)                         ; without the outermost parentheses
  (let ((s (fstr* f)))
    (if (and (string/starts-with? s "(") (string/ends-with? s ")")) (string/substring s 1 -1) s)))

; Strings are byte strings; display widths count UTF-8 characters, that is,
; bytes that are not continuation bytes (0x80-0xBF).
(def cont-lo (string/substring "À" 1))          ; the byte 0x80
(def lead-lo (string/substring "¢" 0 1))        ; 0xC2, the smallest lead byte
(defun ulen (s)
  (count (filter (lambda (c) (not (and (>= (compare c cont-lo) 0) (< (compare c lead-lo) 0))))
                 (string/chars s))))
(defun rep (s n) (apply str (map (lambda (_) s) (range n))))
(defun pad-right (s w) (str s (rep " " (- w (ulen s)))))
(defun pad-left (s w) (str (rep " " (- w (ulen s))) s))

(defun member? (x v) (any? (= x _) v))
(defun butlast (v) (take (dec (count v)) v))
(defun prefix? (p path) (and (<= (count p) (count path)) (= (take (count p) path) p)))
(defun repr (x) (if x (str "'" x "'") "None"))

; ============================================================================
; Parser
; ============================================================================
; Precedence, strongest first: ¬, ∧, ∨, →, ↔. Implication is right
; associative, the other binary connectives left associative.

(def symbols
  {"<=>" "↔" "<->" "↔" "iff" "↔" "↔" "↔"
   "=>" "→" "->" "→" "⇒" "→" "→" "→" "imp" "→"
   "not" "¬" "~" "¬" "!" "¬" "¬" "¬"
   "and" "∧" "^" "∧" "&" "∧" "∧" "∧"
   "or" "∨" "|" "∨" "v" "∨" "∨" "∨"
   "bot" "⊥" "false" "⊥" "⊥" "⊥"
   "(" "(" ")" ")"})
(def token-re
  "^(<=>|<->|=>|->|[()~!^&|]|¬|∧|∨|→|⇒|↔|⊥|[A-Za-z][A-Za-z0-9_]*|[^[:space:]])")

(defun upper-start? (s) (regex/matches? "^[A-Z]" s))
(defun classify-token (raw)
  (let ((key (if (regex/matches? "^[A-Za-z]+$" raw) (string/lower raw) raw)))
    (cond ((and (contains? symbols key) (not (upper-start? raw))) (get symbols key))
          ((contains? symbols raw) (get symbols raw))
          (else raw))))
(defun tokenize (text)
  (loop ((s (string/lstrip text)) (acc []))
    (if (= s "")
        acc
        (let ((tok (get (regex/find token-re s) 0)))
          (recur (string/lstrip (string/substring s (count tok))) (conj acc (classify-token tok)))))))

; Each parse function takes the tokens and a position and returns
; [formula next-position].
(defun peek (toks pos) (get toks pos))

(defun parse-atom (toks pos)
  (let ((tok (peek toks pos)))
    (cond ((= tok nil) (error "Unexpected end of formula."))
          ((= tok "⊥") [bot (inc pos)])
          ((= tok "(")
           (let (([f p] (parse-iff toks (inc pos))))
             (unless (= (peek toks p) ")")
               (error "Expected ')', got " (repr (peek toks p)) "."))
             [f (inc p)]))
          ((upper-start? tok) [[:pred tok] (inc pos)])
          (else (error "Expected an atomic formula, got " (repr tok) ".")))))
(defun parse-not (toks pos)
  (if (= (peek toks pos) "¬")
      (let (([f p] (parse-not toks (inc pos)))) [(neg f) p])
      (parse-atom toks pos)))
(defun left-assoc (sub tok op toks pos)
  (loop (([f p] (sub toks pos)))
    (if (= (peek toks p) tok)
        (let (([g q] (sub toks (inc p)))) (recur [[op f g] q]))
        [f p])))
(defun parse-and (toks pos) (left-assoc parse-not "∧" :and toks pos))
(defun parse-or (toks pos) (left-assoc parse-and "∨" :or toks pos))
(defun parse-imp (toks pos)
  (let (([l p] (parse-or toks pos)))
    (if (= (peek toks p) "→")
        (let (([r q] (parse-imp toks (inc p)))) [[:imp l r] q])
        [l p])))
(defun parse-iff (toks pos) (left-assoc parse-imp "↔" :iff toks pos))

(defun parse (text)
  (let ((toks (tokenize text))
        ([f p] (parse-iff toks 0)))
    (unless (= p (count toks))
      (error "Unexpected token " (repr (get toks p)) " in formula " (repr text) "."))
    f))

; ============================================================================
; Proof objects and Fitch display
; ============================================================================
; A proof is a value {:lines [line ...] :path [n ...] :children {path count}};
; a line is {:idx :depth :path :formula :rule :cites}, and line i is at index
; i - 1. Functions that add to a proof take it as their first argument and
; return the new proof: emit, begin-sub and ensure-scope return [proof idx],
; end-sub returns the proof.

(defun new-proof () {:lines [] :path [] :children {}})
(defun line-at (p idx) (get (get p :lines) (dec idx)))

(defun emit (p formula rule cites)
  (let ((lines (get p :lines))
        (idx (inc (count lines)))
        (path (get p :path)))
    [(assoc p :lines (conj lines {:idx idx :depth (count path) :path path
                                  :formula formula :rule rule :cites cites}))
     idx]))
(defun begin-sub (p assumption)          ; open a subproof on assumption
  (let ((path (get p :path))
        (n (inc (get (get p :children) path 0))))
    (emit (assoc p :children (assoc (get p :children) path n) :path (conj path n))
          assumption "AS" [])))
(defun end-sub (p)
  (when (= (get p :path) []) (error "Cannot close the top-level proof."))
  (assoc p :path (butlast (get p :path))))
(defun ensure-scope (p idx)              ; idx, or a reiteration of it in the current subproof
  (let ((line (line-at p idx)))
    (cond ((= (get line :path) (get p :path)) [p idx])
          ((prefix? (get line :path) (get p :path)) (emit p (get line :formula) "R" [idx]))
          (else (error "Line " idx " is not accessible from the current subproof.")))))

(defun format-line ({:idx idx :depth depth :formula f :rule rule :cites cites} width)
  (let ((formula (str (rep "│ " depth) (fstr f)))
        (head (str (pad-left (str idx) 2) " │ " (pad-right formula width) " " (pad-right rule 5))))
    (if (= cites []) head (str head " " (string/join "," cites)))))
(defun format-blank (depth) (if (= depth 0) "   │" (str "   │ " (rep "│ " depth))))
(defun format-bar (depth len)
  (let ((bar (str "├" (rep "─" (if (> (+ len 2) 3) (+ len 2) 3)))))
    (if (= depth 0) (str "   " bar) (str "   │ " (rep "│ " (dec depth)) bar))))

(defun format-proof (proof)
  (let ((lines (get proof :lines))
        (width (foldl (lambda (w {:depth d :formula f})
                        (let ((n (+ (* 2 d) (ulen (fstr f))))) (if (> n w) n w)))
                      24 lines))
        (last-premise (foldl (lambda (m l) (if (= (get l :rule) "PR") (get l :idx) m)) 0 lines))
        (derived? (any? (lambda (l) (not (= (get l :rule) "PR"))) lines)))
    (string/join "\n"
      (foldl (lambda (rows line)
               (let (({:idx idx :depth d :formula f :rule rule} line)
                     (rows (conj rows (format-line line width))))
                 (cond ((= rule "AS") (conj rows (format-bar d (ulen (fstr f)))))
                       ((and (= idx last-premise) derived?) (conj rows (format-bar 0 (ulen (fstr f)))))
                       ((not (= idx (count lines))) (conj rows (format-blank d)))
                       (else rows))))
             [] lines))))

; ============================================================================
; Proof search
; ============================================================================
; A sequent node is {:goal :rule :kids [node ...] :aux}. Contexts (gamma) are
; vectors kept free of duplicates; their order fixes the order of the search.
;
; Searches are memoized by the set of gamma and the goal. The memo is a map
; passed through the search: each search function takes it first and returns
; [memo node], with node nil when the search fails.

(defun node (goal rule kids aux) {:goal goal :rule rule :kids kids :aux aux})
(defun extend (gamma & fs) (foldl (lambda (g f) (if (member? f g) g (conj g f))) gamma fs))
(defun remove-at (v i) (into (take i v) (drop (inc i) v)))

; Each macro names the memo variable m, which it rebinds to the memo each
; search returns.
;   (with1 m (c search) body): body if the search finds c, else [m nil]
;   (with2 m (c1 search1) (c2 search2) body): search2 runs only if search1 succeeds
;   (first-of m alt ...): the first alternative that finds a node
(defmacro with1 (m (c e) body) `(let (([,m ,c] ,e)) (if ,c ,body [,m nil])))
(defmacro with2 (m (c1 e1) (c2 e2) body) `(with1 ,m (,c1 ,e1) (with1 ,m (,c2 ,e2) ,body)))
(defmacro first-of (m & alts)
  (if (= alts nil)
      `[,m nil]
      `(let (([,m found] ,(car alts))) (if found [,m found] (first-of ,m ,@(cdr alts))))))

(defun search (m gamma goal seen)
  (let ((key [(into #{} gamma) goal]))
    (cond ((contains? m key) [m (get m key)])
          ((contains? seen key) [m nil])
          (else (let (([m r] (search-inner m gamma goal (conj seen key))))
                  [(assoc m key r) r])))))

(defun search-inner (m g goal seen)
  (let ((s (lambda (m gg gl) (search m gg gl seen))))
    (first-of m
      [m (axiom g goal)]
      (right-rule m g goal s)
      (loop ((m m) (i 0))               ; left rules, on each formula of g in turn
        (if (< i (count g))
            (let (([m r] (left-rule m (get g i) (remove-at g i) goal s)))
              (if r [m r] (recur m (inc i))))
            [m nil]))
      (match goal
        ([:or l r] (first-of m
                     (with1 m (c (s m g l)) [m (node goal "R-Or" [c] nil)])
                     (with1 m (c (s m g r)) [m (node goal "R-Or" [c] nil)])))
        (_ [m nil]))
      (if (or (= goal bot) (member? (neg goal) g))
          [m nil]
          (with1 m (c (s m (extend g (neg goal)) bot)) [m (node goal "RAA" [c] nil)])))))

(defun axiom (g goal)                   ; no search needed: a node or nil
  (cond ((member? goal g) (node goal "Ax" [] nil))
        ((member? bot g) (node goal "L-Bot" [] nil))
        (else (let ((f (find-first (lambda (f) (and (= (kind f) :not) (member? (get f 1) g))) g)))
                (when f (node goal "Contra" [] f))))))

(defun right-rule (m g goal s)
  (match goal
    ([:and l r] (with2 m (c1 (s m g l)) (c2 (s m g r)) [m (node goal "R-And" [c1 c2] nil)]))
    ([:imp l r] (with1 m (c (s m (extend g l) r)) [m (node goal "R-Imp" [c] nil)]))
    ([:not x] (with1 m (c (s m (extend g x) bot)) [m (node goal "R-Not" [c] nil)]))
    ([:iff l r] (with2 m (c1 (s m (extend g l) r)) (c2 (s m (extend g r) l))
                       [m (node goal "R-Iff" [c1 c2] nil)]))
    (_ [m nil])))

(defun left-rule (m f rest goal s)
  (match f
    ([:and l r] (with1 m (c (s m (extend rest l r) goal)) [m (node goal "L-And" [c] f)]))
    ([:or l r] (with2 m (c1 (s m (extend rest l) goal)) (c2 (s m (extend rest r) goal))
                      [m (node goal "L-Or" [c1 c2] f)]))
    ([:imp l r] (with2 m (c1 (s m rest l)) (c2 (s m (extend rest r) goal))
                       [m (node goal "L-Imp" [c1 c2] f)]))
    ([:iff l r] (first-of m
                  (with2 m (c1 (s m rest l)) (c2 (s m (extend rest r) goal))
                         [m (node goal "L-Iff" [c1 c2] [f l r])])
                  (with2 m (c1 (s m rest r)) (c2 (s m (extend rest l) goal))
                         [m (node goal "L-Iff" [c1 c2] [f r l])])))
    ([:not inner]
     (match inner
       ([:not x] (with1 m (c (s m (extend rest x) goal)) [m (node goal "L-DNE" [c] f)]))
       ([:or a b] (with1 m (c (s m (extend rest (neg a) (neg b)) goal)) [m (node goal "L-NotOr" [c] f)]))
       ([:and a b] (with2 m (c1 (s m (extend rest (neg a)) goal)) (c2 (s m (extend rest (neg b)) goal))
                          [m (node goal "L-NotAnd" [c1 c2] f)]))
       ([:imp a b] (with1 m (c (s m (extend rest a (neg b)) goal)) [m (node goal "L-NotImp" [c] f)]))
       (_ (with1 m (c (s m rest inner)) [m (node goal "L-Not" [c] f)]))))
    (_ [m nil])))

; ============================================================================
; Translation from the sequent tree to a Fitch proof
; ============================================================================
; env maps formulas to the lines that derive them. translate takes the proof
; p, a node and env, and returns [p env idx]: the extended proof, the env
; with the lines it added, and the line of the node's goal. A subproof gets a
; copy of env, which is dropped when it closes; its lines stay in p.

(defun emit-in (p env f rule cites)     ; [p env idx]
  (let (([p i] (emit p f rule cites))) [p (assoc env f i) i]))
(defun env-with (p env f rule cites)    ; [p env]
  (let (([p e _] (emit-in p env f rule cites))) [p e]))
(defun emit-missing (p env f rule cites) (if (contains? env f) [p env] (env-with p env f rule cites)))

(defun derive (p env assumption child)  ; [p idx]: the endpoint of a subproof deriving child's goal
  (let (([p a] (begin-sub p assumption))
        ([p _ e] (translate p child (assoc env assumption a)))
        ([p e] (ensure-scope p e)))
    [(end-sub p) e]))
(defun raa-sub (p env assumption child target) ; [p env]: target by RAA from a subproof on child
  (let (([p a] (begin-sub p assumption))
        ([p _ i] (translate p child (assoc env assumption a)))
        ([p i] (ensure-scope p i)))
    (env-with (end-sub p) env target "RAA" [i])))

(defun translate (p nd env)
  (let (({:goal goal :rule rule :kids kids :aux aux} nd)
        (k0 (get kids 0))
        (k1 (get kids 1)))
    (if (contains? env goal)
        [p env (get env goal)]
        (match rule
          ("L-Bot" (emit-in p env goal "X" [(get env bot)]))
          ("Contra"
           (let (([p e b] (emit-in p env bot "¬E" [(get env (get aux 1)) (get env aux)])))
             (if (= goal bot) [p e b] (emit-in p e goal "X" [b]))))
          ("R-And"
           (let (([p e i1] (translate p k0 env))
                 ([p e i2] (translate p k1 e)))
             (emit-in p e goal "∧I" [i1 i2])))
          ("R-Imp" (let (([p ep] (derive p env (get goal 1) k0))) (emit-in p env goal "→I" [ep])))
          ("R-Not" (let (([p ep] (derive p env (get goal 1) k0))) (emit-in p env goal "¬I" [ep])))
          ("R-Iff"
           (let (([p fw] (derive p env (get goal 1) k0))
                 ([p bw] (derive p env (get goal 2) k1)))
             (emit-in p env goal "↔I" [fw bw])))
          ("L-And"
           (let (([_ l r] aux)
                 (cg (get k0 :goal))
                 (ci [(get env aux)])
                 ([p e] (cond ((or (= cg l) (= goal l)) (emit-missing p env l "∧E" ci))
                              ((or (= cg r) (= goal r)) (emit-missing p env r "∧E" ci))
                              (else (let (([p e] (emit-missing p env l "∧E" ci)))
                                      (emit-missing p e r "∧E" ci))))))
             (translate p k0 e)))
          ("L-Or"
           (let (([p lp] (derive p env (get aux 1) k0))
                 ([p rp] (derive p env (get aux 2) k1)))
             (emit-in p env goal "∨E" [(get env aux) lp rp])))
          ("L-Imp" (translate-elim p env aux (get aux 2) "→E" k0 k1))
          ("L-Iff" (let (([f _ r] aux)) (translate-elim p env f r "↔E" k0 k1)))
          ("L-Not"
           (let (([p e w] (translate p k0 env))
                 ([p e b] (emit-in p e bot "¬E" [(get e aux) w])))
             (if (= goal bot) [p e b] (emit-in p e goal "X" [b]))))
          ("R-Or" (let (([p e i] (translate p k0 env))) (emit-in p e goal "∨I" [i])))
          ("RAA" (let (([p ep] (derive p env (neg goal) k0))) (emit-in p env goal "RAA" [ep])))
          ("L-DNE" (let (([p e] (translate-dne p env aux))) (translate p k0 e)))
          ("L-NotOr" (let (([p e] (translate-not-or p env aux))) (translate p k0 e)))
          ("L-NotAnd" (translate-not-and p env goal aux k0 k1))
          ("L-NotImp" (let (([p e] (translate-not-imp p env aux))) (translate p k0 e)))
          (_ (error "Unknown proof-search rule " (repr rule) "."))))))

(defun translate-elim (p env formula right elim k0 k1) ; →E or ↔E, then continue with k1
  (let (([p e ai] (translate p k0 env))
        ([p e] (if (contains? e right) [p e] (env-with p e right elim [(get e formula) ai]))))
    (translate p k1 e)))

(defun translate-dne (p env negneg)     ; [p env]: derive f from ¬¬f
  (let ((f (get (get negneg 1) 1)))
    (if (contains? env f)
        [p env]
        (let ((nf (neg f))
              ([p a] (begin-sub p nf))
              ([p _ b] (emit-in p (assoc env nf a) bot "¬E" [(get env negneg) a]))
              ([p b] (ensure-scope p b)))
          (env-with (end-sub p) env f "RAA" [b])))))

(defun translate-not-or (p env neg-or)  ; [p env]: derive ¬a and ¬b from ¬(a ∨ b)
  (let ((disj (get neg-or 1)))
    (foldl (lambda ([p env] sub)
             (if (contains? env (neg sub))
                 [p env]
                 (let (([p a] (begin-sub p sub))
                       ([p ce d] (emit-in p (assoc env sub a) disj "∨I" [a]))
                       ([p _ b] (emit-in p ce bot "¬E" [(get env neg-or) d]))
                       ([p b] (ensure-scope p b)))
                   (env-with (end-sub p) env (neg sub) "¬I" [b]))))
           [p env] [(get disj 1) (get disj 2)])))

(defun translate-not-and (p env goal neg-and k0 k1) ; from ¬(l ∧ r): k0 under ¬l, k1 under ¬r
  (let ((conj-f (get neg-and 1))
        ([_ l r] conj-f))
    (if (= goal bot)
        (let (([p e] (if (contains? env l) [p env] (raa-sub p env (neg l) k0 l)))
              ([p e] (if (contains? e r) [p e] (raa-sub p e (neg r) k1 r)))
              ([p e c] (emit-in p e conj-f "∧I" [(get e l) (get e r)])))
          (emit-in p e bot "¬E" [(get e neg-and) c]))
        (let ((ng (neg goal))
              ([p ngi] (begin-sub p ng))
              (raa-env (assoc env ng ngi))
              ([p ai] (begin-sub p l))
              (env-a (assoc raa-env l ai))
              ([p bi] (begin-sub p r))
              (env-ab (assoc env-a r bi))
              ([p env-ab c] (emit-in p env-ab conj-f "∧I" [ai bi]))
              ([p _ b] (emit-in p env-ab bot "¬E" [(get env neg-and) c]))
              ([p b] (ensure-scope p b))
              (p (end-sub p))
              ([p env-a] (env-with p env-a (neg r) "¬I" [b]))
              ([p env-a i1] (translate p k1 env-a))
              ([p i1] (ensure-scope p i1))
              ([p _ b2] (emit-in p env-a bot "¬E" [ngi i1]))
              ([p b2] (ensure-scope p b2))
              (p (end-sub p))
              ([p raa-env] (env-with p raa-env (neg l) "¬I" [b2]))
              ([p raa-env i0] (translate p k0 raa-env))
              ([p i0] (ensure-scope p i0))
              ([p _ b3] (emit-in p raa-env bot "¬E" [ngi i0]))
              ([p b3] (ensure-scope p b3)))
          (emit-in (end-sub p) env goal "RAA" [b3])))))

(defun translate-not-imp (p env neg-imp) ; [p env]: derive l and ¬r from ¬(l → r)
  (let ((imp (get neg-imp 1))
        ([_ l r] imp)
        ([p e] (if (contains? env l)
                   [p env]
                   (let ((nl (neg l))
                         ([p nli] (begin-sub p nl))
                         (ce (assoc env nl nli))
                         ([p li] (begin-sub p l))
                         ([p ie b] (emit-in p (assoc ce l li) bot "¬E" [nli li]))
                         ([p _ ri] (emit-in p ie r "X" [b]))
                         ([p ri] (ensure-scope p ri))
                         (p (end-sub p))
                         ([p ce i] (emit-in p ce imp "→I" [ri]))
                         ([p _ b2] (emit-in p ce bot "¬E" [(get env neg-imp) i]))
                         ([p b2] (ensure-scope p b2)))
                     (env-with (end-sub p) env l "RAA" [b2])))))
    (if (contains? e (neg r))
        [p e]
        (let (([p ri] (begin-sub p r))
              (ce (assoc e r ri))
              ([p _] (begin-sub p l))
              ([p rin] (ensure-scope p ri))
              (p (end-sub p))
              ([p ce i] (emit-in p ce imp "→I" [rin]))
              ([p _ b] (emit-in p ce bot "¬E" [(get e neg-imp) i]))
              ([p b] (ensure-scope p b)))
          (env-with (end-sub p) e (neg r) "¬I" [b])))))

; ============================================================================
; Proof checker
; ============================================================================

(defun accessible? (cited line)
  (and (< (get cited :idx) (get line :idx)) (prefix? (get cited :path) (get line :path))))
(defun immediate-child? (parent child)
  (and (= (count child) (inc (count parent))) (prefix? parent child)))
(defun first-assumption (lines path)
  (find-first (lambda (l) (and (= (get l :path) path) (= (get l :rule) "AS"))) lines))
(defun require-accessible (line cites)
  (map (lambda (c)
         (unless (accessible? c line)
           (error "Line " (get c :idx) " is not accessible from line " (get line :idx) ".")))
       cites))
(defun check-discharge (lines line endpoint assumption-f endpoint-f)
  (let ((idx (get line :idx)))
    (when (>= (get endpoint :idx) idx) (error "Line " idx " cites a future subproof endpoint."))
    (unless (= (get endpoint :formula) endpoint-f)
      (error "Line " idx " cites a subproof ending with the wrong formula."))
    (unless (immediate-child? (get line :path) (get endpoint :path))
      (error "Line " idx " does not cite an immediate subproof endpoint."))
    (let ((a (first-assumption lines (get endpoint :path))))
      (when (or (= a nil) (not (= (get a :formula) assumption-f)) (> (get a :idx) (get endpoint :idx)))
        (error "Line " idx " has an invalid discharged assumption.")))))

(defun complementary? (a b) (or (= a (neg b)) (= b (neg a))))
(defun elim-ok? (cited f pairs-of)      ; does some order of the two citations license f?
  (any? (lambda ([x y]) (member? [(get y :formula) f] (pairs-of (get x :formula))))
        [[(get cited 0) (get cited 1)] [(get cited 1) (get cited 0)]]))

(defun check-line (lines line)
  (let (({:idx idx :path path :formula f :rule rule :cites cites} line)
        (cited (map (lambda (i)
                      (if (and (>= i 1) (<= i (count lines)))
                          (get lines (dec i))
                          (error "Line " idx " cites a nonexistent line " i ".")))
                    cites))
        (n (count cited))
        (bad (lambda (what) (error "Line " idx " " what))))
    (match rule
      ("PR" (unless (and (= n 0) (= path [])) (bad "is not a valid premise line.")))
      ("AS" (unless (and (= n 0) (not (= path []))) (bad "is not a valid assumption line.")))
      ("R" (unless (= n 1) (bad "is not a valid reiteration line."))
           (require-accessible line cited)
           (unless (= f (get (get cited 0) :formula)) (bad "reiterates the wrong formula.")))
      ("X" (unless (= n 1) (bad "is not a valid explosion line."))
           (require-accessible line cited)
           (unless (= (get (get cited 0) :formula) bot) (bad "does not cite bottom for explosion.")))
      ("∧I" (unless (and (= n 2) (= (kind f) :and)) (bad "is not a valid ∧I line."))
            (require-accessible line cited)
            (unless (= [:and (get (get cited 0) :formula) (get (get cited 1) :formula)] f)
              (bad "conjoins the wrong formulas.")))
      ("∧E" (unless (and (= n 1) (= (kind (get (get cited 0) :formula)) :and)) (bad "is not a valid ∧E line."))
            (require-accessible line cited)
            (let (([_ l r] (get (get cited 0) :formula)))
              (unless (or (= f l) (= f r)) (bad "projects the wrong conjunct."))))
      ("∨I" (unless (and (= n 1) (= (kind f) :or)) (bad "is not a valid ∨I line."))
            (require-accessible line cited)
            (let ((c (get (get cited 0) :formula)))
              (unless (or (= c (get f 1)) (= c (get f 2))) (bad "introduces the wrong disjunction."))))
      ("→E" (unless (= n 2) (bad "is not a valid →E line."))
            (require-accessible line cited)
            (unless (elim-ok? cited f (lambda (g) (match g ([:imp a b] [[a b]]) (_ nil))))
              (bad "is not licensed by →E.")))
      ("↔E" (unless (= n 2) (bad "is not a valid ↔E line."))
            (require-accessible line cited)
            (unless (elim-ok? cited f (lambda (g) (match g ([:iff a b] [[a b] [b a]]) (_ nil))))
              (bad "is not licensed by ↔E.")))
      ("¬E" (unless (and (= n 2) (= f bot)) (bad "is not a valid ¬E line."))
            (require-accessible line cited)
            (unless (complementary? (get (get cited 0) :formula) (get (get cited 1) :formula))
              (bad "does not cite complementary formulas.")))
      ("→I" (unless (and (= n 1) (= (kind f) :imp)) (bad "is not a valid →I line."))
            (check-discharge lines line (get cited 0) (get f 1) (get f 2)))
      ("¬I" (unless (and (= n 1) (= (kind f) :not)) (bad "is not a valid ¬I line."))
            (check-discharge lines line (get cited 0) (get f 1) bot))
      ("RAA" (unless (= n 1) (bad "is not a valid RAA line."))
             (check-discharge lines line (get cited 0) (neg f) bot))
      ("∨E" (unless (and (= n 3) (= (kind (get (get cited 0) :formula)) :or)) (bad "is not a valid ∨E line."))
            (require-accessible line [(get cited 0)])
            (let (([_ l r] (get (get cited 0) :formula)))
              (check-discharge lines line (get cited 1) l f)
              (check-discharge lines line (get cited 2) r f))
            (when (= (get (get cited 1) :path) (get (get cited 2) :path))
              (bad "reuses the same subproof twice for ∨E.")))
      ("↔I" (unless (and (= n 2) (= (kind f) :iff)) (bad "is not a valid ↔I line."))
            (check-discharge lines line (get cited 0) (get f 1) (get f 2))
            (check-discharge lines line (get cited 1) (get f 2) (get f 1))
            (when (= (get (get cited 0) :path) (get (get cited 1) :path))
              (bad "reuses the same subproof twice for ↔I.")))
      (_ (bad (str "has unknown rule " (repr rule) "."))))))

(defun check-proof (proof expected)
  (let ((lines (get proof :lines)))
    (foldl (lambda (_ line) (check-line lines line)) nil lines)
    (when expected
      (let ((last-line (get lines (dec (count lines)))))
        (when (or (= lines []) (not (= (get last-line :formula) expected))
                  (not (= (get last-line :path) [])))
          (error "The proof does not end with the requested top-level conclusion."))))))

; ============================================================================
; Proving
; ============================================================================

(defun prove (premises goal)            ; a checked proof, or nil if there is none
  (let (([_ root] (search {} (into [] premises) goal #{})))
    (when root
      (let (([p env] (foldl (lambda ([p e] f) (let (([p i] (emit p f "PR" []))) [p (assoc e f i)]))
                            [(new-proof) {}] premises))
            ([p _ r] (translate p root env))
            (last-line (line-at p r)))
        (unless (= (get last-line :formula) goal)
          (error "Internal translation did not derive the requested goal."))
        (let ((p (if (and (= (get last-line :path) (get p :path)) (= r (count (get p :lines))))
                     p
                     (get (emit p goal "R" [r]) 0))))
          (check-proof p goal)
          p)))))

; ============================================================================
; File interface
; ============================================================================

(defun read-problem (path)              ; [premise-texts conclusion-text]
  (let (([premises conclusion past]
         (foldl (lambda ([ps c past] raw)
                  (let ((line (string/strip raw)))
                    (cond ((= line "") [ps c past])
                          ((and (not past) (regex/matches? "^-{5,}$" line)) [ps c t])
                          ((not past) [(conj ps line) c past])
                          ((= c nil) [ps line past])
                          (else (error "The conclusion part must contain a single nonblank formula line.")))))
                [[] nil nil] (string/split (slurp path) "\n"))))
    (unless past (error "Missing separator line of five or more hyphens."))
    (unless conclusion (error "Missing conclusion after the separator."))
    [premises conclusion]))

; Errors stop the script: tau prints "error: <message>" on stderr and exits
; with status 1.
(defun main (argv)
  (match argv
    ((path)
     (let (([premise-texts conclusion-text] (read-problem path))
           (proof (prove (map parse premise-texts) (parse conclusion-text))))
       (unless proof (error "No proof found."))
       (println (format-proof proof))))
    (_ (error "Usage: tau prover.tl problem.nd"))))

(main args)
