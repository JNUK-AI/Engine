"""A tall crown without independent corroboration cannot become a confirmed observation."""

from z3 import And, Bools, Implies, Not, Or

tall, local, vegetation, clear, duplicate = Bools("tall local vegetation clear duplicate")


def screened(evidence):
    admit = And(clear, Not(duplicate), Or(Not(tall), evidence))
    return Implies(admit, And(Not(duplicate), Implies(tall, And(local, vegetation))))


domain = Or(local, vegetation)
claim = screened(And(local, vegetation))
witness = And(tall, clear, Not(duplicate), local, vegetation)
mutant = screened(Or(local, vegetation))
