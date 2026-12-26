"""Opposite class errors cancel regionally while violating both classes."""

from z3 import And, Ints

amount, error = Ints("amount error")

domain = And(amount > error, error > 0)
claim = And(amount + error != amount, amount - error != amount)
witness = amount >= 0
# Relax the guard on error > 0.
mutant_domain = And(amount > error, error >= 0)
