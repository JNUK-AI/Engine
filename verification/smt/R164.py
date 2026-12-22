"""A private study requires permission for local composition."""

from z3 import Bools, Implies, Not, Or

private, local = Bools("private local")
allowed = Or(Not(private), local)

domain = private
claim = Implies(allowed, local)
witness = local
mutant = local
