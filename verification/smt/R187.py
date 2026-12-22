"""A level request cannot energize an unpowered transfer."""

from z3 import And, BoolVal, Bools, Implies

power, enabled, levelCall = Bools("power enabled levelCall")
accepted = And(power, enabled, levelCall)

domain = BoolVal(True)
claim = Implies(accepted, power)
witness = accepted
mutant = Implies(And(enabled, levelCall), power)
