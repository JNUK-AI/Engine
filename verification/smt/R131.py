"""One millimetre over one square metre gives one million microlitres."""

from z3 import And, Reals

depth, area = Reals("depth area")

domain = And(depth == 1, area == 1)
claim = depth * area * 1000000 == 1000000
witness = depth > 0
# Relax the guard on depth == 1.
mutant_domain = area == 1
