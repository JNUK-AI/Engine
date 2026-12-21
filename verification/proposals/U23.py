"""One millimetre over one square metre gives one million microlitres."""

from z3 import And, Reals

depth, area = Reals("depth area")

domain = And(depth == 1, area == 1)
claim = depth * area * 1000000 == 1000000
witness = depth > 0
mutant = depth * area * 1000 == 1000000
