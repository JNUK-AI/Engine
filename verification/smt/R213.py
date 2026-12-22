"""Stale content cannot pass bundle validation."""

from z3 import And, BoolVal, Bools, Implies

supported, complete, hashesMatch = Bools("supported complete hashesMatch")
accepted = And(supported, complete, hashesMatch)

domain = BoolVal(True)
claim = Implies(accepted, hashesMatch)
witness = accepted
mutant = Implies(And(supported, complete), hashesMatch)
