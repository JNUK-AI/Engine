"""Documentary support alone cannot enable a simulated asset."""

from z3 import And, Ints, Not, Or

document, rule = Ints("document rule")
domain = And(document == 1, rule == 0)
eligible = And(document >= 0, rule > 0)
claim = Not(eligible)
witness = And(document == 1)
# Relax the guard on rule == 0.
mutant_domain = document == 1
