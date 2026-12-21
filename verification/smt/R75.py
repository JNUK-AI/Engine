"""Free-space admission cannot overfill a bounded store."""

from z3 import And, If, Reals

stock, cap, request = Reals("stock capacity request")
domain = And(stock >= 0, stock <= cap, request >= 0)
accepted = If(request <= cap - stock, request, cap - stock)
claim = stock + accepted <= cap
witness = request > cap - stock
mutant = stock + request <= cap
