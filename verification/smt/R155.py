"""Positive unmet volume breaches a zero shortfall allowance."""

from z3 import And, Ints

requested, served = Ints("requested served")

domain = And(requested > served, served >= 0)
claim = requested - served > 0
witness = served == 0
# Relax the guard on requested > served.
mutant_domain = And(requested >= served, served >= 0)
