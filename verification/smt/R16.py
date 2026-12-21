"""Launcher argument validation allows at most one project."""

from z3 import And, Bool, If, Implies, Ints, Not, Or

position, paths = Ints("position paths")
is_world = Bool("is_world")


def step(limit):
    accepted = Or(Not(is_world), paths < limit)
    return Implies(accepted, paths + If(is_world, 1, 0) <= 1)


domain = And(position >= 0, paths >= 0, paths <= 1, paths <= position)
claim = step(1)
witness = And(is_world, paths == 0)
mutant = step(2)
