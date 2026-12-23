"""An odd equal split requires a remainder award."""

from z3 import And, Ints

half, total = Ints("half total")

domain = And(half >= 0, total == 2 * half + 1)
claim = half + half + 1 == total
witness = half >= 0
mutant = half + half == total
