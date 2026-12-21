"""A tapered kerb joins full pavement height to a flush landing without overshoot."""

from z3 import And, Implies, Reals

distance, ramp, height = Reals("distance ramp height")


def taper(run):
    level = height * distance / run
    return And(
        level >= 0,
        level <= height,
        Implies(distance == 0, level == 0),
        Implies(distance == ramp, level == height),
    )


domain = And(ramp > 0, height > 0, distance >= 0, distance <= ramp)
claim = taper(ramp)
witness = distance == ramp
mutant = taper(ramp / 2)
