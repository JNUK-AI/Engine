"""A failed assembly cannot replace a retained snapshot."""

from z3 import And, Bool, If, Ints, Not

old, new = Ints("old new")
valid = Bool("valid")

domain = And(old != new, Not(valid))
claim = If(valid, new, old) == old
witness = old == 1
# Relax the guard on Not(valid).
mutant_domain = old != new
