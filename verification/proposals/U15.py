"""Gain equal to the deficit reaches the target head."""

from z3 import Reals

available, target = Reals("available target")

domain = available < target
claim = available + (target - available) == target
witness = available > 0
mutant = available == target
