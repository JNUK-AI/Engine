"""Saturating mixed audio preserves in-range samples and bounds output to the signed unit interval."""

from z3 import Abs, And, If, Implies, Reals

ambient, local = Reals("ambient local")
mixed = ambient + local


def in_range(limit):
    output = If(mixed < -1, -1, If(mixed > limit, limit, mixed))
    return And(Abs(output) <= 1, Implies(Abs(mixed) <= 1, output == mixed))


domain = And(Abs(ambient) <= 1, Abs(local) <= 1)
claim = in_range(1)
witness = mixed < -1
mutant = in_range(2)
