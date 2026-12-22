"""An accepted refill fits the opening space."""

from z3 import And, If, Ints

offer, space = Ints("offer space")
grant = If(offer <= space, offer, space)

domain = And(offer >= 0, space >= 0)
claim = And(grant <= offer, grant <= space)
witness = offer == space
mutant = offer <= space
