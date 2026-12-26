"""A consumed share and its pending remainder exhaust delivery."""

from z3 import And, Ints

delivered, pending = Ints("delivered pending")

domain = And(delivered > pending, pending >= 0)
claim = delivered - pending + pending == delivered
witness = And(pending > 0, pending == 1)
mutant = delivered + pending == delivered
