"""At the minimum pressure head the pressure gate admits demand."""

from z3 import And, Reals

h, y, minimum = Reals("head elevation minimum")
domain = And(minimum >= 0, h == y + minimum)
claim = h - y >= minimum
witness = minimum > 0
mutant = h - y > minimum
