"""Unknown clearance prevents a confirmed gravity profile."""

from z3 import And, BoolVal, Bools, Implies

continuous, fallValid, clearanceKnown, clear = Bools("continuous fallValid clearanceKnown clear")
accepted = And(continuous, fallValid, clearanceKnown, clear)

domain = BoolVal(True)
claim = Implies(accepted, clearanceKnown)
witness = accepted
mutant = Implies(And(continuous, fallValid, clear), clearanceKnown)
