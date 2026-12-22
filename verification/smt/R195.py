"""A patch cannot accept two simultaneous rain sources."""

from z3 import And, BoolVal, Bools, Implies, Not, Or, Xor

live, scenario = Bools("live scenario")

domain = BoolVal(True)
claim = Implies(Xor(live, scenario), Not(And(live, scenario)))
witness = live
mutant = Implies(Or(live, scenario), Not(And(live, scenario)))
