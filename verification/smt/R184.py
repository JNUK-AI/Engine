"""A settled count at the search limit cannot admit another junction."""

from z3 import And, Ints, Or

settled, limit = Ints("settled limit")

domain = And(limit > 0, settled == limit)
claim = settled + 1 > limit
witness = limit == 1
# Relax the guard on settled == limit.
mutant_domain = And(limit > 0, Or(settled == limit, (settled) == (limit) - 1))
