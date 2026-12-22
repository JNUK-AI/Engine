"""A partial latency series cannot pass its budget."""

from z3 import And, BoolVal, Bools, Implies

complete, comparable, withinLimit = Bools("complete comparable withinLimit")
accepted = And(complete, comparable, withinLimit)

domain = BoolVal(True)
claim = Implies(accepted, complete)
witness = accepted
mutant = Implies(And(comparable, withinLimit), complete)
