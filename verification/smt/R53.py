"""Clipping a boundary at an exclusion preserves only disjoint qualifying fragments."""

from z3 import And, If, Or, Reals

a, b, start, end, minimum = Reals("a b start end minimum")


def fragments(cut):
    left = If(cut - a >= minimum, cut - a, 0)
    right = If(b - end >= minimum, b - end, 0)
    return And(
        a + left <= start,
        b - right >= end,
        Or(left == 0, left >= minimum),
        Or(right == 0, right >= minimum),
    )


domain = And(a <= start, start < end, end <= b, minimum > 0)
claim = fragments(start)
witness = And(start - a < minimum, b - end >= minimum)
mutant = fragments(end)
