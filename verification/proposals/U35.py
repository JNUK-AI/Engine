"""Positive unmet volume breaches a zero shortfall allowance."""

from z3 import And, Ints

requested, served = Ints("requested served")

domain = And(requested > served, served >= 0)
claim = requested - served > 0
witness = served == 0
mutant = requested - served == 0
