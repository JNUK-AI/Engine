"""Capture and retained runoff partition the original offer."""

from z3 import And, Ints

offer, captured = Ints("offer captured")

domain = And(offer >= captured, captured >= 0)
claim = offer - captured + captured == offer
witness = And(captured > 0, offer >= 0)
mutant = offer + captured == offer
