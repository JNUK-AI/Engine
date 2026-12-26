"""A duplicated consumer contributes once to the combined slot."""

from z3 import And, Ints

a, b = Ints("a b")
combined = a + b + a - a

domain = And(a >= 0, b >= 0)
claim = combined == a + b
witness = And(a > 0, b > 0)
mutant = combined == a + b + a
