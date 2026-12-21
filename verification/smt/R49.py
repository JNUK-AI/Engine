"""Conflicting controls veto an otherwise inferred pedestrian signal."""

from z3 import And, Bools, Implies, Not, Or

nearby, opposing, left, right, explicit = Bools("conflict opposing left right explicit")


def infer(clear):
    inferred = And(Not(explicit), opposing, left, right, clear)
    return Implies(inferred, And(Not(nearby), left, right))


domain = Or(opposing, explicit)
claim = infer(Not(nearby))
witness = And(Not(nearby), Not(explicit), opposing, left, right)
mutant = infer(Or(Not(nearby), opposing))
