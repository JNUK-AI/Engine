"""An opening-full buffer has no space for new product despite a debit."""

from z3 import And, Ints

capacity, stock, debit = Ints("capacity stock debit")

domain = And(capacity == stock, stock >= debit, debit > 0)
claim = capacity - stock == 0
witness = stock == debit
mutant = capacity - stock + debit == 0
