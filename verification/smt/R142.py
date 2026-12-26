"""A diverted volume already credited to an outlet cannot increase its total again."""

from z3 import And, Ints

ordinary, spill = Ints("ordinary spill")

domain = And(ordinary >= 0, spill >= 0)
claim = ordinary + spill - spill == ordinary
witness = And(spill > 0, ordinary > 0)
mutant = ordinary + spill + spill == ordinary + spill
