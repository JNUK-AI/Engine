"""An empty intermediate store supplies no same-step feed."""

from z3 import And, If, Ints

opening, receipt = Ints("opening receipt")

domain = And(opening == 0, receipt > 0)
claim = If(opening < receipt, opening, receipt) == 0
witness = receipt == 1
# Relax the guard on opening == 0.
mutant_domain = receipt > 0
