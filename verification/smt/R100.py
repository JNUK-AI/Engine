"""Pausing preserves nonzero phase and fractional carry."""

from z3 import And, Bool, If, Ints

slot, carry, size = Ints("slot carry size")
paused = Bool("paused")
domain = And(slot > 0, slot < size, carry > 0, paused)
claim = And(If(paused, slot, (slot + 1) % size) == slot, If(paused, carry, 0) == carry)
witness = slot == size - 1
# Relax the guard on paused.
mutant_domain = And(slot > 0, slot < size, carry > 0)
