"""A reserved identity cannot be assigned to a new asset."""

from z3 import And, BoolVal, Bools, Implies

unused, typed, uniqueKey = Bools("unused typed uniqueKey")
accepted = And(unused, typed, uniqueKey)

domain = BoolVal(True)
claim = Implies(accepted, unused)
witness = accepted
mutant = Implies(And(typed, uniqueKey), unused)
