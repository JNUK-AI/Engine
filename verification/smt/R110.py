"""An exact upper pressure limit is inside the permitted interval."""

from z3 import And, Or, Reals

low, high, head = Reals("low high head")
domain = And(low >= 0, high > low, head == high)
claim = And(head >= low, head <= high)
witness = low > 0
# Relax the guard on head == high.
mutant_domain = And(low >= 0, high > low, Or(head == high, (head) == (high) + 1))
