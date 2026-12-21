"""The two terrain triangles agree along their common diagonal."""

from z3 import And, Implies, Reals

a, b, c, d, u, v = Reals("nw ne sw se u v")
upper = (1 - u) * a + v * d + (u - v) * b


def joins(last):
    lower = (1 - v) * a + u * last + (v - u) * c
    return Implies(u == v, And(upper == lower, upper == a + u * (d - a)))


domain = And(u >= 0, u <= 1, v >= 0, v <= 1)
claim = joins(d)
witness = And(u == v, u > 0, u < 1, a != d)
mutant = joins(b)
