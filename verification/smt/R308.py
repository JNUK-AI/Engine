"""A full blocked main grants no new space."""

from z3 import And, If, Ints, Or

capacity, stock, released, offered = Ints("capacity stock released offered")
room = capacity - stock + released
domain = And(capacity > 0, stock == capacity, released == 0, offered > 0)
claim = If(offered < room, offered, room) == 0
witness = And(capacity == 5, offered == 1)
# Relax the guard on stock == capacity.
mutant_domain = And(
    capacity > 0,
    Or(stock == capacity, (stock) == (capacity) + 1),
    released == 0,
    offered > 0,
)
