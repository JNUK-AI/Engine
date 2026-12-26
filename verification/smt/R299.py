"""A single missing measurement prevents a complete series."""

from z3 import And, Ints, Or

required, actual = Ints("required actual")

domain = And(required > 0, actual == required - 1)
claim = actual < required
witness = required >= 0
# Relax the guard on actual == required - 1.
mutant_domain = And(required > 0, Or(actual == required - 1, (actual) == (required - 1) + 1))
