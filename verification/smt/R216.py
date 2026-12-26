"""Detached installations cannot supply new readers."""

from z3 import And, Bool, If, Ints

old, new = Ints("old new")
detach = Bool("detach")
current = If(detach, 0, new)
retained = old

domain = And(old > 0, new > 0, old != new, detach)
claim = And(current == 0, retained == old)
witness = old == 1
# Relax the guard on detach.
mutant_domain = And(old > 0, new > 0, old != new)
