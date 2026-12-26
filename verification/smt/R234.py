"""A positive addition to a maximum service total exceeds signed storage."""

from z3 import Int

amount = Int("amount")

domain = amount > 0
claim = (2 ** 63 - 1) + amount >= 2 ** 63
witness = amount >= 0
# Relax the guard on amount > 0.
mutant_domain = amount >= 0
