"""A single pressure breach excludes an otherwise feasible choice."""

from z3 import And, Ints, Not

low, high, head = Ints("low high head")

domain = And(low >= 0, high >= low, head > high)
claim = Not(And(low <= head, head <= high))
witness = low >= 0
# Relax the guard on head > high.
mutant_domain = And(low >= 0, high >= low, head >= high)
