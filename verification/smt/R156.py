"""A missing limit cannot pass even with a zero measurement."""

from z3 import And, If, Int, Ints, Not

present, value = Ints("present value")

domain = And(present == 0, value == 0)
claim = Not(And(present == 1, value <= 0))
witness = value == 0
# Relax the guard on present == 0.
mutant_domain = value == 0
