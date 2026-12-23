"""A positive allocation requires positive total weight."""

from z3 import And, Ints, Not

weight, total = Ints("weight total")

domain = And(weight == 0, total > 0)
claim = Not(And(total > 0, weight > 0))
witness = weight >= 0
mutant = weight > 0
