"""A positive import above free space overfills the well."""

from z3 import And, Ints

stock, capacity, imported = Ints("stock capacity imported")
domain = And(capacity >= stock, stock >= 0, imported > capacity - stock)
claim = stock + imported > capacity
witness = And(stock == 4, capacity == 5, imported == 2)
mutant = imported > capacity
