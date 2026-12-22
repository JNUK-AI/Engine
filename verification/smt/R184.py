"""A settled count at the search limit cannot admit another junction."""

from z3 import And, Ints

settled, limit = Ints("settled limit")

domain = And(limit > 0, settled == limit)
claim = settled + 1 > limit
witness = limit == 1
mutant = settled + 1 <= limit
