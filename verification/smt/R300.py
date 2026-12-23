"""A single unit over a performance limit fails the inclusive check."""

from z3 import And, Ints

limit, actual = Ints("limit actual")

domain = And(limit > 0, actual == limit + 1)
claim = actual > limit
witness = limit >= 0
mutant = actual <= limit
