"""Restarting one advanced session cannot reset an independent running clock."""

from z3 import And, Ints

running, restart = Ints("running restart")

domain = And(running > 0, restart == 0)
claim = running > restart
witness = running >= 0
mutant = running == restart
