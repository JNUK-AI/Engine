"""Blocked routes prevent publication even when all other findings are advisory."""

from z3 import And, Implies, Ints

blocked, errors, reviews = Ints("blocked errors reviews")


def safe(tolerance):
    publish = And(errors == 0, blocked <= tolerance)
    return And(Implies(publish, blocked == 0), Implies(And(blocked == 0, errors == 0), publish))


domain = And(blocked >= 0, errors >= 0, reviews >= 0)
claim = safe(0)
witness = And(blocked == 0, errors == 0, reviews > 0)
mutant = safe(1)
