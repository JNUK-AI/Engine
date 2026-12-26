"""A remaining boundary allowance limits overflow after ordinary release."""

from z3 import And, If, Ints

limit, ordinary, overflow = Ints("limit ordinary overflow")

domain = And(limit > ordinary, ordinary >= 0, overflow > limit)
claim = ordinary + If(overflow < limit - ordinary, overflow, limit - ordinary) <= limit
witness = And(ordinary > 0, ordinary == 1)
mutant = ordinary + limit <= limit
