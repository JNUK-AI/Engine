"""A commissioned inlet requires a compatible receiver and positive rating."""

from z3 import And, Bools, Implies, Int, Not, Or

permission, cell, runoff, combined = Bools("permission cell runoff combined")
rating = Int("rating")
compatible = Or(runoff, combined)
eligible = And(permission, cell, compatible, rating > 0)

domain = And(rating >= 0, Not(And(runoff, combined)))
claim = Implies(eligible, And(compatible, rating > 0))
witness = And(eligible, combined)
mutant = Implies(And(permission, cell, rating > 0), compatible)
