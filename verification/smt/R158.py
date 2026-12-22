"""The nearest 95th percentile rank covers at least 95 percent."""

from z3 import And, If, Int, Ints, Not

count = Int("count")

domain = count > 0
claim = ((95 * count + 99) / 100) * 100 >= 95 * count
witness = count == 21
mutant = (95 * count / 100) * 100 >= 95 * count
