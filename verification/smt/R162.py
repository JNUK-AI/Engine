"""A retained report from another session cannot be current."""

from z3 import And, Bool, Ints, Not

origin, current = Ints("origin current")
present = Bool("present")

domain = And(origin != current, present)
claim = Not(And(present, origin == current))
witness = origin < current
# Relax the guard on origin != current.
mutant_domain = present
