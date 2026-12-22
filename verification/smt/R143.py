"""Retrying the same successful tick preserves the duty slot."""

from z3 import And, Ints

tick, period = Ints("tick period")

domain = And(period > 1, tick >= 0, tick % period == period - 1)
claim = (tick + period) % period == tick % period
witness = tick == 1
mutant = (tick + 1) % period == tick % period
