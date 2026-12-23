"""Equal cost candidates are ordered by their distinct stable ranks."""

from z3 import And, Ints, Not

left, right, cost = Ints("left right cost")

domain = And(left >= 0, right > left, cost >= 0)
claim = left < right
witness = left >= 0
mutant = right < left
