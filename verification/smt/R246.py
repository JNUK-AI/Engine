"""A positive loop cannot improve a shortest path."""

from z3 import And, Ints, Not

cost, loop = Ints("cost loop")

domain = And(cost >= 0, loop > 0)
claim = cost + loop > cost
witness = cost >= 0
mutant = cost + loop <= cost
