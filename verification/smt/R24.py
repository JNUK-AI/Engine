"""A circular walker cannot pass through the finite thickness of a rail on its normal."""

from z3 import And, If, Reals

position, radius, centre, thickness = Reals("position radius centre thickness")


def clear(half):
    stop = If(position + radius > centre - half, centre - half - radius, position)
    return stop + radius <= centre - thickness / 2


domain = And(radius > 0, thickness > 0)
claim = clear(thickness / 2)
witness = position > centre
mutant = clear(0)
