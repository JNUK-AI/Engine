"""A wall gap below the required clearance cannot pass."""

from z3 import And, Ints, Not

gap, minimum = Ints("gap minimum")

domain = And(gap >= 0, minimum > gap)
claim = gap < minimum
witness = gap >= 0
# Relax the guard on minimum > gap.
mutant_domain = And(gap >= 0, minimum >= gap)
