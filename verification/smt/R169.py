"""Compatible overlapping assets need an explicit connection."""

from z3 import And, BoolVal, Bools, Implies

connected, compatible, authorised = Bools("connected compatible authorised")
accepted = And(connected, compatible, authorised)

domain = BoolVal(True)
claim = Implies(accepted, connected)
witness = accepted
mutant = Implies(And(compatible, authorised), connected)
