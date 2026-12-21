"""The final residual completes a two-slot integer budget."""

from z3 import And, Ints

total, first = Ints("total first")

domain = And(first >= 0, total > first)
claim = first + (total - first) == total
witness = first > 0
mutant = first == total
