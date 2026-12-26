"""Two positive simultaneous grants exceed either grant alone."""

from z3 import And, Ints

left, right = Ints("left right")

domain = And(left > 0, right > 0)
claim = left + right > left
witness = left >= 0
# Relax the guard on right > 0.
mutant_domain = And(left > 0, right >= 0)
