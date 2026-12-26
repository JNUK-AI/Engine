"""A wet well cannot reach a start threshold above its capacity."""

from z3 import And, Ints, Not

capacity, start, stock = Ints("capacity start stock")

domain = And(capacity >= 0, start > capacity, stock >= 0, stock <= capacity)
claim = stock < start
witness = capacity >= 0
# Relax the guard on start > capacity.
mutant_domain = And(capacity >= 0, start >= capacity, stock >= 0, stock <= capacity)
