---------------------------- MODULE History ----------------------------
EXTENDS Naturals
VARIABLES past, future, branched
Init == /\ past = 0 /\ future = 0 /\ branched = FALSE
Commit == /\ past' = IF past < 64 THEN past + 1 ELSE past
          /\ future' = 0 /\ branched' = TRUE
Undo == /\ past > 0 /\ past' = past - 1 /\ future' = future + 1
        /\ branched' = FALSE
Redo == /\ future > 0 /\ past' = past + 1 /\ future' = future - 1
        /\ branched' = FALSE
Next == Commit \/ Undo \/ Redo
Bound == /\ past \in 0..64 /\ future \in 0..64 /\ past + future <= 64
         /\ branched => future = 0
vars == <<past, future, branched>>
\* If commits stop, a fair sequence of undos without redos drains the history.
Progress == (<>[] [Undo]_vars /\ WF_vars(Undo)) => <>[](past = 0)
========================================================================
