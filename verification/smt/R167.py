"""A matching value on a different field cannot support surveyed status."""

from z3 import And, BoolVal, Bools, Implies

direct, sameField, sameValue = Bools("direct sameField sameValue")
accepted = And(direct, sameField, sameValue)

domain = BoolVal(True)
claim = Implies(accepted, sameField)
witness = accepted
mutant = Implies(And(direct, sameValue), sameField)
