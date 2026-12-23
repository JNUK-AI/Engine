"""A fixed invert above the cover limit is infeasible."""

from z3 import And, Ints

ground, invert, minimum = Ints("ground invert minimum")

domain = And(ground >= invert, minimum > ground - invert)
claim = invert > ground - minimum
witness = ground >= 0
mutant = invert <= ground - minimum
