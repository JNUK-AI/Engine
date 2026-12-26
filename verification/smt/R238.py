"""An unmatched profile cannot supply a missing measurement."""

from z3 import And, If, Ints

category, required = Ints("category required")

domain = And(category >= 0, required > category)
claim = If(category == required, 1, 0) == 0
witness = category >= 0
# Relax the guard on required > category.
mutant_domain = And(category >= 0, required >= category)
