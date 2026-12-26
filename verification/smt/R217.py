"""A paused session does not advance its water clock."""

from z3 import And, Bool, If, Int

tick = Int("tick")
paused = Bool("paused")

domain = And(tick >= 0, paused)
claim = tick + If(paused, 0, 1) == tick
witness = tick == 0
# Relax the guard on paused.
mutant_domain = tick >= 0
