"""Complete periods alone cannot excuse a stock discontinuity."""

from z3 import And, Implies, Ints

before, after, periods = Ints("before after periods")
domain = And(periods >= 2, before >= 0, after >= 0)
claim = Implies(And(periods >= 2, before == after), after - before == 0)
witness = before == after
mutant = Implies(periods >= 2, after - before == 0)
