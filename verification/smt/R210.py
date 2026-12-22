"""Two outlet classes share the remaining boundary capacity."""

from z3 import And, If, Ints

limit, ordinary, spill = Ints("limit ordinary spill")
first = If(ordinary < limit, ordinary, limit)
second = If(spill < limit - first, spill, limit - first)

domain = And(limit >= 0, ordinary >= 0, spill >= 0)
claim = And(second >= 0, first + second <= limit)
witness = And(first > 0, second > 0)
mutant = first + If(spill < limit, spill, limit) <= limit
