"""An unauthorised abstraction cannot admit a positive offer."""

from z3 import And, Bools, If, Int, Not

allowed, available = Bools("allowed available")
offer = Int("offer")
domain = And(offer > 0, Not(allowed), available)
claim = If(And(allowed, available), offer, 0) == 0
witness = offer == 1
mutant = If(available, offer, 0) == 0
