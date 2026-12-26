"""A retained running command without power cannot grant flow."""

from z3 import And, Bools, If, Int, Not

running, powered = Bools("running powered")
stock = Int("stock")
domain = And(running, Not(powered), stock > 0)
claim = If(And(running, powered), stock, 0) == 0
witness = stock == 1
# Relax the guard on Not(powered).
mutant_domain = And(running, stock > 0)
