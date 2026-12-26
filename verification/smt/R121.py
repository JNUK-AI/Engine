"""Two distinct positive contributions exceed either branch alone."""

from z3 import And, Ints

a, b = Ints("a b")

domain = And(a > 0, b > 0)
combined = a + b
claim = And(combined > a, combined > b)
witness = a == b
# Relax the guard on a > 0.
mutant_domain = And(a >= 0, b > 0)
