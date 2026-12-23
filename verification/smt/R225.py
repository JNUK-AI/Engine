"""A known failure dominates missing metrics."""

from z3 import Bools, If

failure, missing = Bools("failure missing")
verdict = If(failure, 2, If(missing, 1, 0))

domain = failure
claim = verdict == 2
witness = missing
mutant = If(missing, 1, 2) == 2
