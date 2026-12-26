"""Assigned and unmatched volumes partition total demand."""

from z3 import And, Ints

total, served = Ints("total served")

domain = And(total >= served, served > 0)
claim = served + (total - served) == total
witness = And(total > served, served == 1)
mutant = served == total
