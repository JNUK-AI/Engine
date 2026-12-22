"""An incompatible parent prevents composition."""

from z3 import And, BoolVal, Bools, Implies

framesMatch, parentsMatch, approved = Bools("framesMatch parentsMatch approved")
accepted = And(framesMatch, parentsMatch, approved)

domain = BoolVal(True)
claim = Implies(accepted, parentsMatch)
witness = accepted
mutant = Implies(And(framesMatch, approved), parentsMatch)
