"""A mapped route with capacity still requires release permission."""

from z3 import And, BoolVal, Bools, Implies

route, permission, budget = Bools("route permission budget")
accepted = And(route, permission, budget)

domain = BoolVal(True)
claim = Implies(accepted, permission)
witness = accepted
mutant = Implies(And(route, budget), permission)
