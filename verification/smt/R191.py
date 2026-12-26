"""A failed collection tick retains opening stock."""

from z3 import And, Bool, If, Ints, Not

opening, closing = Ints("opening closing")
committed = Bool("committed")
result = If(committed, closing, opening)

domain = And(opening != closing, Not(committed))
claim = result == opening
witness = opening > 0
# Relax the guard on Not(committed).
mutant_domain = opening != closing
