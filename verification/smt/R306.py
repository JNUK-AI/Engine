"""The priority grant leaves only residual budget."""

from z3 import And, If, Ints

budget, first, second = Ints("budget first second")
one = If(first < budget, first, budget)
two = If(second < budget - one, second, budget - one)
domain = And(budget > 0, first >= 0, second >= 0)
claim = And(one + two <= budget, two <= second)
witness = And(budget == 5, first == 4, second == 3)
mutant = one + If(second < budget, second, budget) <= budget
