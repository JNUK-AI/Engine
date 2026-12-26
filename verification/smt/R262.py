"""A finite receiving store retains excess beyond its remaining room."""

from z3 import And, Ints, Not

room, offer = Ints("room offer")

domain = And(room >= 0, offer > room)
claim = offer - room > 0
witness = room >= 0
# Relax the guard on offer > room.
mutant_domain = And(room >= 0, offer >= room)
