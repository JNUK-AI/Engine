"""Roadside wall correction cannot move protected cells or samples beyond one metre."""

from z3 import Abs, And, Bools, If, Implies, Not, Or, Reals

distance, old, road, fraction = Reals("distance old road fraction")
protected, supported = Bools("protected supported")


def correction(limit):
    accepted = And(supported, Not(protected), distance <= limit)
    new = If(accepted, old + fraction * (road - old), old)
    return And(Implies(Or(protected, distance > 1), new == old), Abs(new - road) <= Abs(old - road))


domain = And(distance >= 0, fraction >= 0, fraction <= 1)
claim = correction(1)
witness = And(supported, Not(protected), road != old, distance == 1, fraction > 0)
mutant = correction(2)
