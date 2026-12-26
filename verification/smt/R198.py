"""Successive grants share opening stock and receiving space."""

from z3 import And, Ints, Or
water, space, a, b = Ints("water space a b")
domain = And(a > 0, b >= 0, a <= water, a <= space, b <= water-a, b <= space-a)
claim = And(a+b <= water, a+b <= space)
witness = b > 0
# Relax the guard on b <= water - a.
mutant_domain = And(
    a > 0,
    b >= 0,
    a <= water,
    a <= space,
    Or(b <= water - a, (b) == (water - a) + 1),
    b <= space - a,
)
