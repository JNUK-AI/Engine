"""Mandatory failures and missing results both withhold acceptance."""

from z3 import And, If, Ints, Implies

failed, missing, required = Ints("failed missing required")
domain = And(required >= 2, failed >= 0, missing >= 0, failed + missing <= required)
verdict = If(failed > 0, 2, If(missing > 0, 1, 0))
claim = Implies(verdict == 0, required - failed - missing == required)
witness = verdict == 0
mutant = Implies(failed == 0, missing == 0)
