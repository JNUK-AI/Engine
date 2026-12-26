"""Two distinct pipe depths at one surface elevation remain vertically distinct."""

from z3 import And, Reals

surface, a, b = Reals("surface a b")
domain = And(a > b, b > 0)
claim = surface - a < surface - b
witness = a == b + 1
# Relax the guard on a > b.
mutant_domain = And(a >= b, b > 0)
