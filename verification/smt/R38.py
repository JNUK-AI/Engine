"""Centimetre rounding changes a measured height difference by at most one centimetre."""

from z3 import Abs, And, Implies, Ints, Q, Reals

a, b = Reals("a_cm b_cm")
ra, rb = Ints("rounded_a rounded_b")


def bounded(tolerance):
    admitted = And(Abs(ra - a) <= Q(1, 2), Abs(rb - b) <= tolerance)
    return Implies(admitted, Abs((rb - ra) - (b - a)) <= 1)


domain = a != b
claim = bounded(Q(1, 2))
witness = And(a < 0, b > 0, Abs(ra - a) < Q(1, 2), Abs(rb - b) < Q(1, 2))
mutant = bounded(1)
