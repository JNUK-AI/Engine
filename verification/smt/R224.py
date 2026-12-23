"""A partial replay cannot certify its horizon."""

from z3 import And, Ints, Implies

scheduled, committed, horizon = Ints("scheduled committed horizon")
domain = And(horizon > 0, scheduled == horizon, committed >= 0, committed <= scheduled)
remaining = scheduled - committed
claim = Implies(remaining == 0, committed == horizon)
witness = remaining == 0
mutant = Implies(scheduled == horizon, committed == horizon)
