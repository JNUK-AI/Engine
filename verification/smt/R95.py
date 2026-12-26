"""A compatible link still needs both endpoints."""

from z3 import And, Bools, Not

start, finish, compatible = Bools("start finish compatible")
domain = And(start, Not(finish), compatible)
claim = Not(And(start, finish, compatible))
witness = start
# Relax the guard on Not(finish).
mutant_domain = And(start, compatible)
