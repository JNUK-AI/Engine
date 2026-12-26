"""An invalid opening leaves the last valid setting unchanged."""

from z3 import And, If, Not, Reals

old, new = Reals("old new")
valid = And(new >= 0, new <= 1)
domain = And(old >= 0, old <= 1, Not(valid))
claim = If(valid, new, old) == old
witness = new > 1
# Relax the guard on Not(valid).
mutant_domain = And(old >= 0, old <= 1)
