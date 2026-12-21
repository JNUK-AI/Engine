"""Doubling positive resistance cannot increase the magnitude of a capped linear request."""

from z3 import Abs, And, If, Reals

delta, resistance, cap = Reals("head_difference resistance effective_rating")
domain = And(resistance > 0, cap >= 0)
rate = Abs(delta) / resistance
slower = Abs(delta) / (2 * resistance)
base = If(rate < cap, rate, cap)
claim = If(slower < cap, slower, cap) <= base
witness = And(delta < 0, rate > cap, slower < cap)
mutant = If(2 * rate < cap, 2 * rate, cap) <= base
