"""A rejected duplicate leaves opening inventory unchanged."""

from z3 import And, Ints, Not

opening, amount, duplicate = Ints("opening amount duplicate")

domain = And(opening >= 0, amount > 0, duplicate == 1)
claim = opening + (1 - duplicate) * amount == opening
witness = opening >= 0
# Relax the guard on duplicate == 1.
mutant_domain = And(opening >= 0, amount > 0)
