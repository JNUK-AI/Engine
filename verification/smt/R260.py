"""An understated receipt cannot reconcile committed branch debits."""

from z3 import And, Ints, Not

left, right, receipt = Ints("left right receipt")

domain = And(left > 0, right > 0, receipt == left)
claim = receipt != left + right
witness = left >= 0
# Relax the guard on right > 0.
mutant_domain = And(left > 0, right >= 0, receipt == left)
