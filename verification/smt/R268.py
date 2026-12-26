"""A combined port without explicit permission cannot receive runoff."""

from z3 import And, Ints, Not

offer, permitted = Ints("offer permitted")

domain = And(offer > 0, permitted == 0)
claim = offer * permitted == 0
witness = offer >= 0
# Relax the guard on permitted == 0.
mutant_domain = offer > 0
