"""A symmetric width adjustment preserves the centreline of a connected approach."""

from z3 import And, Reals

left, right, desired = Reals("left right desired")
delta = desired - (right - left)


def section(offset):
    a, b = left - offset, right + delta / 2
    return And(a + b == left + right, b - a == desired)


domain = And(right > left, desired > 0)
claim = section(delta / 2)
witness = desired > right - left
mutant = section(0)
