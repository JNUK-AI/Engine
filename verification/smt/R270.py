"""A return credited after capture stays outside that capture budget."""

from z3 import And, Ints, Not

opening, returned = Ints("opening returned")

domain = And(opening >= 0, returned > 0)
claim = opening < opening + returned
witness = opening >= 0
# Relax the guard on returned > 0.
mutant_domain = And(opening >= 0, returned >= 0)
