"""Sixty consecutive slots advance the previous closing by exactly one second."""

from z3 import Int

tick = Int("tick")
domain = tick >= 0
claim = (tick + 60) / 60 == tick / 60 + 1
witness = tick == 0
mutant = (tick + 59) / 60 == tick / 60 + 1
