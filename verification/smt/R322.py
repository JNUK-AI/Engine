"""The difference of two Celsius points equals their difference in kelvins."""

from z3 import And, Q, Reals

x, y, origin = Reals("x y origin")
domain = And(origin == Q(27315, 100), x >= -origin, y >= -origin)
claim = (x + origin) - (y + origin) == x - y
witness = And(x == 1, y == 0)
mutant = (x + origin) - (y + origin) == (x - y) * 1.8
