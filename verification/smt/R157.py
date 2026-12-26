"""Exceeding memory alone prevents a joint performance pass."""

from z3 import And, Bool, Ints, Not

used, limit = Ints("used limit")
timeOk = Bool("timeOk")

domain = And(used > limit, limit > 0, timeOk)
claim = Not(And(timeOk, used <= limit))
witness = limit == 1
# Relax the guard on used > limit.
mutant_domain = And(used >= limit, limit > 0, timeOk)
