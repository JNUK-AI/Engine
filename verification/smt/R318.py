"""A dry interval with no mobility or capture change preserves total stored water."""

from z3 import And, Ints

cell, port, captured = Ints("cell port captured")
domain = And(cell > 0, port >= 0, captured == 0)
claim = cell - captured + port == cell + port
witness = port == 0
# Relax the guard on captured == 0.
mutant_domain = And(cell > 0, port >= 0)
