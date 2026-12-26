"""A disabled station keeps its opening inventory."""

from z3 import And, If, Ints

opening, requested, powered = Ints("opening requested powered")
domain = And(opening >= requested, requested > 0, powered == 0)
claim = opening - If(powered == 1, requested, 0) == opening
witness = And(opening == 5, requested == 2)
# Relax the guard on powered == 0.
mutant_domain = And(opening >= requested, requested > 0)
