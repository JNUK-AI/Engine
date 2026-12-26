"""Any mandatory failure prevents unanimous acceptance."""

from z3 import And, Ints

passed, failed, missing = Ints("passed failed missing")

domain = And(passed >= 0, failed > 0, missing >= 0)
claim = passed < passed + failed + missing
witness = passed >= 0
# Relax the guard on failed > 0.
mutant_domain = And(passed >= 0, failed >= 0, missing >= 0)
