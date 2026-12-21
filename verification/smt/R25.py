"""Distinct open and close thresholds prevent door chatter in the dead band."""

from z3 import And, Bool, If, Implies, Reals

distance, opening, closing = Reals("distance opening closing")
opened = Bool("opened")


def stable(limit):
    next_open = If(opened, distance < limit, distance <= opening)
    return Implies(And(distance > opening, distance < closing), next_open == opened)


domain = And(distance >= 0, opening > 0, closing > opening)
claim = stable(closing)
witness = And(opened, distance > opening, distance < closing)
mutant = stable(opening)
