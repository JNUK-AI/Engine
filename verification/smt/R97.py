"""Deduplicating a repeated consumer preserves its single request."""

from z3 import If, Int

demand = Int("demand")

domain = demand >= 0
claim = If(demand > 0, demand, 0) == demand
witness = demand == 1
mutant = 2 * demand == demand
