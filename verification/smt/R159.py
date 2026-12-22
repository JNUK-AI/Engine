"""A hidden class remains invisible when its service is enabled."""

from z3 import And, Bools, Not

service, category = Bools("service category")

domain = And(service, Not(category))
claim = Not(And(service, category))
witness = service
mutant = Not(service)
