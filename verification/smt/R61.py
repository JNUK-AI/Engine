"""Explicit facility classification takes precedence over inference."""

from z3 import And, If, Implies, Ints

mapped, inferred = Ints("mapped inferred")


def classify(use_source):
    result = If(use_source, mapped, inferred)
    return And(Implies(mapped > 0, result == mapped), Implies(mapped == 0, result == inferred))


domain = And(mapped >= 0, inferred >= 0)
claim = classify(mapped != 0)
witness = And(mapped > 0, inferred > 0, mapped != inferred)
mutant = classify(inferred == 0)
