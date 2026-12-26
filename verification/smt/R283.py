"""A revision mismatch prevents a consistent join."""

from z3 import And, Ints

expected, actual = Ints("expected actual")

domain = And(expected >= 0, actual > expected)
claim = actual != expected
witness = expected >= 0
# Relax the guard on actual > expected.
mutant_domain = And(expected >= 0, actual >= expected)
