"""A plan crossing with sufficient vertical clearance meets separation."""

from z3 import And, Reals

upper, lower, gap = Reals("upper lower gap")

domain = And(gap > 0, upper >= lower + gap)
claim = upper - lower >= gap
witness = upper == lower + gap
mutant = upper == lower
