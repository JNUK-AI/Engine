---------------------------- MODULE Profile ----------------------------
EXTENDS Naturals
VARIABLES selected, active, snapshot, opening
vars == <<selected, active, snapshot, opening>>
Init == /\ selected = 0 /\ active = FALSE /\ snapshot = 0 /\ opening = 0
Select == /\ selected' = 1 - selected
          /\ UNCHANGED <<active, snapshot, opening>>
Reject == UNCHANGED vars
Play == /\ ~active /\ active' = TRUE
        /\ snapshot' = selected /\ opening' = selected /\ UNCHANGED selected
Stop == /\ active /\ active' = FALSE
        /\ snapshot' = 0 /\ opening' = 0 /\ UNCHANGED selected
Next == Select \/ Reject \/ Play \/ Stop
Frozen == /\ selected \in 0..1 /\ snapshot = opening
          /\ ~active => snapshot = 0
Released == WF_vars(Stop) => [](active => <>(~active))
========================================================================
