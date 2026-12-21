"""Repair without input cannot replenish a previous loss."""

from z3 import And, If, Ints

stock, request, previous = Ints("stock request previous")
domain = And(stock >= 0, request >= 0, previous >= 0)
loss = If(request > stock, stock, request)
repaired = stock - loss
total = previous + loss
claim = And(repaired >= 0, repaired + total == stock + previous, repaired <= stock)
witness = And(request > stock, stock > 0, previous > 0)
mutant = repaired + loss + total == stock + previous
