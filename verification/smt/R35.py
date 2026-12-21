"""Deck interpolation stays between endpoint elevations on the supported span."""

from z3 import And, Implies, Or, Reals

start, end, t = Reals("start end t")
level = start + (end - start) * t
inside = Or(And(start <= level, level <= end), And(end <= level, level <= start))

domain = start != end
claim = Implies(And(t >= 0, t <= 1), inside)
witness = And(t > 0, t < 1)
mutant = Implies(t >= 0, inside)
