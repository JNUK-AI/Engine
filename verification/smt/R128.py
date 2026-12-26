"""A plan crossing with sufficient vertical clearance meets separation."""

from z3 import And, Or, Reals

upper, lower, gap = Reals("upper lower gap")

domain = And(gap > 0, upper >= lower + gap)
claim = upper - lower >= gap
witness = upper == lower + gap
# Relax the guard on upper >= lower + gap.
mutant_domain = And(gap > 0, Or(upper >= lower + gap, (upper) == (lower + gap) - 1))
