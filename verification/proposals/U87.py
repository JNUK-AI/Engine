"""Shared intake cannot grant two claims each equal to the full capacity."""

from z3 import Int

capacity = Int("capacity")

domain = capacity > 0
claim = 2 * capacity > capacity
witness = capacity >= 0
mutant = 2 * capacity <= capacity
