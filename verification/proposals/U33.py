"""Equal parallel branches each carry half the imposed demand."""

from z3 import Real

demand = Real("demand")

domain = demand > 0
claim = demand / 2 + demand / 2 == demand
witness = demand == 1
mutant = demand / 2 == demand
