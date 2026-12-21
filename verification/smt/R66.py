"""Symmetric taper keeps upper tower cross-sections inside the base."""

from z3 import And, Reals

base, top, t = Reals("base_half_width top_half_width height_fraction")


def contained(scale):
    half = base + scale * (top - base)
    return And(half >= top, half <= base, -half >= -base)


domain = And(base > top, top > 0, t >= 0, t <= 1)
claim = contained(t)
witness = And(t > 0, t < 1)
mutant = contained(2 * t)
