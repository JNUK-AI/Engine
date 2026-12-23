"""Product and declared loss account for the full converted volume."""

from z3 import And, Ints

converted, loss = Ints("converted loss")

domain = And(converted > loss, loss > 0)
claim = converted - loss + loss == converted
witness = converted >= 0
mutant = converted - loss == converted
