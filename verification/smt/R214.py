"""Acceptance requires complete typed bindings."""

from z3 import And, BoolVal, Bools, Implies

typed, complete = Bools("typed complete")
accepted = And(typed, complete)

domain = BoolVal(True)
claim = Implies(accepted, complete)
witness = accepted
mutant = Implies(typed, complete)
