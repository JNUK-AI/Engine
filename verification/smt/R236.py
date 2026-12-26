"""A parent without evidence blocks a supported derivation."""

from z3 import And, Ints

known, parents = Ints("known parents")

domain = And(known >= 0, parents > known)
claim = parents - known > 0
witness = known >= 0
# Relax the guard on parents > known.
mutant_domain = And(known >= 0, parents >= known)
