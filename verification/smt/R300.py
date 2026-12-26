"""A single unit over a performance limit fails the inclusive check."""

from z3 import And, Ints, Or

limit, actual = Ints("limit actual")

domain = And(limit > 0, actual == limit + 1)
claim = actual > limit
witness = limit >= 0
# Relax the guard on actual == limit + 1.
mutant_domain = And(limit > 0, Or(actual == limit + 1, (actual) == (limit + 1) - 1))
