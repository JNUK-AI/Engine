"""A second tile cannot increase the shared capture budget."""

from z3 import And, If, Ints

stock, first, rating = Ints("stock first rating")
domain = And(stock > 0, first > 0, first <= stock, rating > 0)
second = If(rating < stock - first, rating, stock - first)
claim = first + second <= stock
witness = And(first == stock, second == 0)
mutant = first + If(rating < stock, rating, stock) <= stock
