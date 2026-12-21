"""Two bounded captures cannot overdraw the cell."""

from z3 import And, Ints

stock, first, second = Ints("stock first second")

domain = And(first > 0, second >= 0, first + second <= stock)
claim = stock - first - second >= 0
witness = first + second == stock
mutant = stock - first - second > 0
