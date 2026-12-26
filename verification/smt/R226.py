"""An exact pressure boundary is within inclusive limits."""

from z3 import And, Or, Reals

low, high, head = Reals("low high head")
domain = And(low < high, Or(head == low, head == high))
claim = And(low <= head, head <= high)
witness = head == high
# Relax the guard on low < high.
mutant_domain = Or(head == low, head == high)
