"""An exhausted unsuccessful trial preserves opening stock."""

from z3 import And, If, Int, Ints, Not

opening, trial, success = Ints("opening trial success")

domain = And(opening >= 0, trial > opening, success == 0)
claim = If(success == 1, trial, opening) == opening
witness = opening == 0
# Relax the guard on success == 0.
mutant_domain = And(opening >= 0, trial > opening)
