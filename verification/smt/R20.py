"""The eased climb reaches the requested displacement with zero vertical speed at both endpoints."""

from z3 import Abs, And, If, Implies, Reals

duration, rise, t = Reals("duration rise t")
u = If(t < 0, 0, If(t > duration, 1, t / duration))


def smooth(curvature):
    displacement = rise * u * u * (3 - curvature * u)
    velocity = rise * 6 * u * (1 - u) / duration
    return And(
        Implies(t <= 0, And(displacement == 0, velocity == 0)),
        Implies(t >= duration, And(displacement == rise, velocity == 0)),
        Abs(displacement) <= Abs(rise),
    )


domain = duration > 0
claim = smooth(2)
witness = And(t == duration, rise > 0)
mutant = smooth(1)
