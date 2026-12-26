"""A measured failure remains decisive alongside missing reports."""

from z3 import And, If, Ints

failed, missing = Ints("failed missing")
domain = And(failed > 0, missing > 0)
verdict = If(failed > 0, -1, If(missing > 0, 0, 1))
claim = verdict == -1
witness = And(failed == 1, missing == 1)
# Relax the guard on failed > 0.
mutant_domain = And(failed >= 0, missing > 0)
