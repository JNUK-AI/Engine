"""A newly admitted batch is immature."""

from z3 import And, If, Ints

tick, delay, now = Ints("tick delay now")
domain = And(tick > 0, delay > 0, now >= tick, now < tick + delay)
claim = If(now >= tick + delay, 1, 0) == 0
witness = And(tick == 2, delay == 2, now == 3)
# Relax the guard on now < tick + delay.
mutant_domain = And(tick > 0, delay > 0, now >= tick, now <= tick + delay)
