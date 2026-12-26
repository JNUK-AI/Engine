"""At the minimum pressure head the pressure gate admits demand."""

from z3 import And, Or, Reals

h, y, minimum = Reals("head elevation minimum")
domain = And(minimum >= 0, h == y + minimum)
claim = h - y >= minimum
witness = minimum > 0
# Relax the guard on h == y + minimum.
mutant_domain = And(minimum >= 0, Or(h == y + minimum, (h) == (y + minimum) - 1))
