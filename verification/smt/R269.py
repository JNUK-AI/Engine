"""A full receiving store admits no positive surcharge."""

from z3 import And, Ints, Or

stock, capacity, offer = Ints("stock capacity offer")

domain = And(stock == capacity, capacity >= 0, offer > 0)
claim = capacity - stock == 0
witness = stock >= 0
# Relax the guard on stock == capacity.
mutant_domain = And(Or(stock == capacity, (stock) == (capacity) + 1), capacity >= 0, offer > 0)
