"""A repeated dash and gap pattern preserves the specified clear interval."""

from z3 import And, Int, Reals

origin, dash, gap = Reals("origin dash gap")
index = Int("index")


def spacing(period):
    first_end = origin + index * period + dash
    next_start = origin + (index + 1) * period
    return And(next_start - first_end == gap, next_start > first_end)


domain = And(index >= 0, dash > 0, gap > 0)
claim = spacing(dash + gap)
witness = index > 1
# Relax the guard on gap > 0.
mutant_domain = And(index >= 0, dash > 0, gap >= 0)
