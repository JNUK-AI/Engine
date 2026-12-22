"""New product cannot fund a downstream opening withdrawal."""

from z3 import And, If, Ints

opening, made, demand = Ints("opening made demand")
grant = If(demand < opening, demand, opening)

domain = And(opening >= 0, made > 0, demand >= 0)
claim = opening + made - grant >= made
witness = demand > opening
mutant = opening + made - demand >= made
