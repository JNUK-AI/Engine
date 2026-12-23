"""A single missing measurement prevents a complete series."""

from z3 import And, Ints

required, actual = Ints("required actual")

domain = And(required > 0, actual == required - 1)
claim = actual < required
witness = required >= 0
mutant = actual >= required
