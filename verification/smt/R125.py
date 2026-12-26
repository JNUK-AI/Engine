"""Positive static lift consumes part of the available gain."""

from z3 import And, Reals

gain, lift = Reals("gain lift")

domain = And(gain > lift, lift > 0)
claim = gain - lift < gain
witness = lift == 1
# Relax the guard on lift > 0.
mutant_domain = And(gain > lift, lift >= 0)
