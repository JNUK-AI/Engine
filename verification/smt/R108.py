"""Insufficient opening space caps admission."""

from z3 import And, If, Ints

offer, space = Ints("offer space")

domain = And(offer > space, space >= 0)
claim = If(offer < space, offer, space) == space
witness = space > 0
# Relax the guard on offer > space.
mutant_domain = space >= 0
