"""Product, secondary output and declared loss account for the full converted volume."""

from z3 import And, Ints

converted, loss, secondary = Ints("converted loss secondary")
product = converted - loss - secondary

domain = And(product >= 0, secondary >= 0, loss > 0)
claim = product + secondary + loss == converted
witness = And(secondary > 0, converted >= 0)
mutant = product + loss == converted
