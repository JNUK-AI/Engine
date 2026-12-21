"""Clipping an existing parcel edge cannot create length outside the crop interval."""

from z3 import And, If, Implies, Reals

a, b, west, east = Reals("a b west east")
lo = If(a < west, west, a)


def clip(hi):
    length = If(hi > lo, hi - lo, 0)
    return And(length <= b - a, length <= east - west, Implies(length > 0, And(lo >= west, hi <= east)))


domain = And(a < b, west < east)
claim = clip(If(b > east, east, b))
witness = And(a < west, b > east)
mutant = clip(b)
