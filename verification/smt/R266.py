"""A blocked seam cannot transfer a positive runoff volume."""

from z3 import And, Ints, Not

water, blocked = Ints("water blocked")

domain = And(water > 0, blocked == 1)
claim = water * (1 - blocked) == 0
witness = water >= 0
# Relax the guard on blocked == 1.
mutant_domain = water > 0
