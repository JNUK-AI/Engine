"""An explicit surveyed port without permission cannot admit an offer."""

from z3 import And, Bools, If, Int, Not

surveyed, authorised, available = Bools("surveyed authorised available")
offer = Int("offer")
domain = And(surveyed, Not(authorised), available, offer > 0)
claim = If(And(authorised, available), offer, 0) == 0
witness = available
mutant = If(And(surveyed, available), offer, 0) == 0
