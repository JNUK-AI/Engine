"""A rejected second cannot advance a committed tick even after partial progress."""

from z3 import And, If, Ints

tick, completed = Ints("tick completed")
domain = And(tick >= 0, completed > 0, completed < 60)
claim = If(completed == 60, tick + 60, tick) == tick
witness = completed == 59
# Relax the guard on completed < 60.
mutant_domain = And(tick >= 0, completed > 0, completed <= 60)
