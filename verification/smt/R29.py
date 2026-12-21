"""Scaling combined tyre demand to the friction circle bounds contact force."""

from z3 import And, If, Reals

longitudinal, lateral, demand, grip, load = Reals("longitudinal lateral demand grip load")
limit = grip * load


def bounded(scale):
    return (longitudinal * scale) ** 2 + (lateral * scale) ** 2 <= limit**2


domain = And(demand > 0, demand**2 == longitudinal**2 + lateral**2, grip > 0, load >= 0)
claim = bounded(If(demand > limit, limit / demand, 1))
witness = And(longitudinal == 3, lateral == 4, limit == 4)
mutant = bounded(1)
