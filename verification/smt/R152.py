"""A positive storage change reduces the through-flow needed for continuity."""

from z3 import And, If, Int, Ints, Not

incoming, outgoing, stored = Ints("incoming outgoing stored")

domain = And(stored > 0, outgoing > 0, incoming == outgoing + stored)
claim = incoming - outgoing - stored == 0
witness = stored == 1
mutant = incoming == outgoing
