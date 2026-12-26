"""One uncleared ancestor prevents complete redistribution clearance."""

from z3 import And, Ints

ancestors, cleared = Ints("ancestors cleared")

domain = And(ancestors > cleared, cleared >= 0)
claim = cleared < ancestors
witness = ancestors >= 0
# Relax the guard on ancestors > cleared.
mutant_domain = And(ancestors >= cleared, cleared >= 0)
