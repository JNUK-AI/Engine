"""Inferred vegetation needs independent support and cannot override a mapped boundary."""

from z3 import And, Bools, If, Implies, Not, Or

mapped, sustained, independent = Bools("mapped sustained independent")


def precedence(override):
    inferred = And(sustained, independent)
    choice = If(And(mapped, Not(override)), 1, If(inferred, 2, If(mapped, 1, 0)))
    return And(Implies(mapped, choice == 1), Implies(choice == 2, And(independent, sustained)))


domain = Or(mapped, sustained)
claim = precedence(False)
witness = And(mapped, sustained, independent)
mutant = precedence(sustained)
