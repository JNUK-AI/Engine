"""A paused manual step advances exactly one successful tick."""

from z3 import And, Bools, If, Int, Not

tick = Int("tick")
paused, manual = Bools("paused manual")

domain = And(tick >= 0, paused, manual)
claim = tick + If(And(paused, Not(manual)), 0, 1) == tick + 1
witness = tick == 0
# Relax the guard on manual.
mutant_domain = And(tick >= 0, paused)
