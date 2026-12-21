"""A shorter route wins and equal lengths select the smaller terminal ID."""

from z3 import And, If, Ints

a, b, x, y = Ints("a b x y")
domain = And(a >= 0, b >= a, x >= 0, y > x)
winner = If(a < b, x, If(x < y, x, y))
claim = winner == x
witness = a == b
mutant = If(a < b, x, y) == x
