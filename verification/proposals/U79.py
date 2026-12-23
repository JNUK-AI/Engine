"""The smaller stock caps a source grant despite a larger rating."""

from z3 import And, If, Ints

stock, rate = Ints("stock rate")

domain = And(stock >= 0, rate > stock)
claim = If(rate < stock, rate, stock) == stock
witness = stock >= 0
mutant = rate <= stock
