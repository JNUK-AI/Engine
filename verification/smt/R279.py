"""A zero outlet budget blocks positive product discharge."""

from z3 import And, If, Ints

product, budget = Ints("product budget")

domain = And(product > 0, budget == 0)
claim = If(product < budget, product, budget) == 0
witness = product >= 0
# Relax the guard on product > 0.
mutant_domain = budget == 0
