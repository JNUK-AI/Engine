"""Two weighted slots with carried remainder conserve an odd budget."""

from z3 import Int

budget = Int("budget")
domain = budget > 0
first = budget / 2
second = (budget + budget % 2) / 2
claim = first + second == budget
witness = budget == 5
# Round both halves down, including when the budget is even.
mutant = first + budget / 2 == budget
