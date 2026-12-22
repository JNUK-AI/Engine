"""An unbalanced trial cannot replace the previous ledger."""

from z3 import And, Bool, If, Ints, Not

priorReport, trialReport = Ints("priorReport trialReport")
balanced = Bool("balanced")
result = If(balanced, trialReport, priorReport)

domain = And(priorReport != trialReport, Not(balanced))
claim = result == priorReport
witness = priorReport > 0
mutant = trialReport == priorReport
