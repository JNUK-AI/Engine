"""Two distinct measurements remain distinguishable under unit scaling."""

from z3 import And, Reals

a, b, scale = Reals("a b scale")

domain = And(a != b, scale > 0)
claim = a * scale != b * scale
witness = a < b
# Relax the guard on scale > 0.
mutant_domain = And(a != b, scale >= 0)
