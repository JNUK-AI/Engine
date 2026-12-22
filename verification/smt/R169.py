"""Compatible overlapping assets need an explicit connection."""

from z3 import And, BoolVal, Bools, Implies

connected, compatible, authorized = Bools("connected compatible authorized")
accepted = And(connected, compatible, authorized)

domain = BoolVal(True)
claim = Implies(accepted, connected)
witness = accepted
mutant = Implies(And(compatible, authorized), connected)
