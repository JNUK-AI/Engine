"""Multiple qualifying priority pairs cannot select a unique junction winner."""

from z3 import And, Bools, If, Implies, Not, Or

a, b, c = Bools("pair_ab pair_bc pair_ac")
count = If(a, 1, 0) + If(b, 1, 0) + If(c, 1, 0)


def choice(limit):
    choice = If(count <= limit, If(a, 1, If(b, 2, If(c, 3, 0))), 0)
    return And(Implies(choice != 0, count == 1), Implies(count == 1, choice != 0))


domain = Or(a, b, c)
claim = choice(1)
witness = And(Not(a), b, Not(c))
mutant = choice(2)
