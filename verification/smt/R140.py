"""An opening-full buffer has no space for new product despite a debit."""

from z3 import And, Ints, Or

capacity, stock, debit = Ints("capacity stock debit")

domain = And(capacity == stock, stock >= debit, debit > 0)
claim = capacity - stock == 0
witness = stock == debit
# Relax the guard on capacity == stock.
mutant_domain = And(Or(capacity == stock, (capacity) == (stock) + 1), stock >= debit, debit > 0)
