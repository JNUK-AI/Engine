"""Removing overlap counts a shared footprint only once."""

from z3 import And, Ints, Not

roof, hard, overlap = Ints("roof hard overlap")

domain = And(roof >= overlap, hard >= overlap, overlap > 0)
claim = roof + hard - overlap < roof + hard
witness = roof >= 0
# Relax the guard on overlap > 0.
mutant_domain = And(roof >= overlap, hard >= overlap, overlap >= 0)
