"""A shortened run cannot meet two complete daily periods."""

from z3 import And, Ints

day, ticks = Ints("day ticks")

domain = And(day > 0, ticks == 2 * day - 1)
claim = ticks < 2 * day
witness = day >= 0
mutant = ticks >= 2 * day
