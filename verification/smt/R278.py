"""Two closed cycles accumulate both product credits despite finite capacity."""

from z3 import And, Ints, Not

opening, product = Ints("opening product")

domain = And(opening >= 0, product > 0)
claim = opening + 2 * product > opening + product
witness = opening >= 0
# Relax the guard on product > 0.
mutant_domain = And(opening >= 0, product >= 0)
