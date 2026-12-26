"""Two collocated fields with distinct asset keys remain distinct."""

from z3 import And, Ints

left, right, location = Ints("left right location")

domain = And(left >= 0, right > left, location >= 0)
claim = left != right
witness = left >= 0
# Relax the guard on right > left.
mutant_domain = And(left >= 0, right >= left, location >= 0)
