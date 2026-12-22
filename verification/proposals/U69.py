"""Conflicting control writes cannot pass scenario execution."""

from z3 import And, BoolVal, Bools, Implies

knownTarget, conflictFree, complete = Bools("knownTarget conflictFree complete")
accepted = And(knownTarget, conflictFree, complete)

domain = BoolVal(True)
claim = Implies(accepted, conflictFree)
witness = accepted
mutant = Implies(And(knownTarget, complete), conflictFree)
