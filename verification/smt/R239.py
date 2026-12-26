"""An odd equal split requires a remainder award."""

from z3 import And, Ints, Or

half, total = Ints("half total")

domain = And(half >= 0, total == 2 * half + 1)
claim = half + half + 1 == total
witness = half >= 0
# Relax the guard on total == 2 * half + 1.
mutant_domain = And(half >= 0, Or(total == 2 * half + 1, (total) == (2 * half + 1) + 1))
