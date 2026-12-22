"""An unavailable supply boundary cannot grant an offer."""

from z3 import And, BoolVal, Bools, Implies

eligible, available, compatible = Bools("eligible available compatible")
accepted = And(eligible, available, compatible)

domain = BoolVal(True)
claim = Implies(accepted, available)
witness = accepted
mutant = Implies(And(eligible, compatible), available)
