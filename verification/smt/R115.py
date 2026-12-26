"""Gain equal to the deficit reaches the target head."""

from z3 import And, Reals

available, target = Reals("available target")

domain = available <= target
claim = available + (target - available) == target
witness = And(available < target, available > 0)
mutant = available == target
