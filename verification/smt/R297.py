"""A shortened run cannot meet two complete daily periods."""

from z3 import And, Ints, Or

day, ticks = Ints("day ticks")

domain = And(day > 0, ticks == 2 * day - 1)
claim = ticks < 2 * day
witness = day >= 0
# Relax the guard on ticks == 2 * day - 1.
mutant_domain = And(day > 0, Or(ticks == 2 * day - 1, (ticks) == (2 * day - 1) + 1))
