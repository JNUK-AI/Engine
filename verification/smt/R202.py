"""Carrying the first closing stock cancels the interval boundary."""

from z3 import And, Ints
opening, a, b, loss = Ints("opening a b loss")
middle = opening + a - loss
domain = And(opening >= 0, a >= 0, b >= 0, loss >= 0, middle >= 0)
claim = middle+b+loss == opening+a+b
witness = middle > 0
mutant = b+loss == opening+a+b
