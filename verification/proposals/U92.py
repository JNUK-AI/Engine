"""A full receiving store admits no positive surcharge."""

from z3 import And, Ints

stock, capacity, offer = Ints("stock capacity offer")

domain = And(stock == capacity, capacity >= 0, offer > 0)
claim = capacity - stock == 0
witness = stock >= 0
mutant = capacity - stock >= offer
