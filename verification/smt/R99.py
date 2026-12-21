"""Two weighted slots with carried remainder conserve an odd budget."""

from z3 import And, Int

budget = Int("budget")
domain = And(budget > 0, budget % 2 == 1)
first = budget / 2
second = (budget + budget % 2) / 2
claim = first + second == budget
witness = budget == 5
mutant = first + budget / 2 == budget
