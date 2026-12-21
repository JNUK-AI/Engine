"""Nonpositive head difference closes a gravity gate."""

from z3 import Not, Reals

up, down = Reals("up down")
domain = up <= down
claim = Not(up > down)
witness = up == down
mutant = Not(up >= down)
