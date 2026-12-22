"""A cyclic extension cannot complete a collector."""

from z3 import And, BoolVal, Bools, Implies

acyclic, eligible, withinBudget = Bools("acyclic eligible withinBudget")
accepted = And(acyclic, eligible, withinBudget)

domain = BoolVal(True)
claim = Implies(accepted, acyclic)
witness = accepted
mutant = Implies(And(eligible, withinBudget), acyclic)
