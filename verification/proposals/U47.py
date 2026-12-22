"""Delivery at excessive pressure cannot pass the joint check."""

from z3 import And, BoolVal, Bools, Implies

solved, aboveMinimum, belowMaximum, delivered = Bools("solved aboveMinimum belowMaximum delivered")
accepted = And(solved, aboveMinimum, belowMaximum, delivered)

domain = BoolVal(True)
claim = Implies(accepted, belowMaximum)
witness = accepted
mutant = Implies(And(solved, aboveMinimum, delivered), belowMaximum)
