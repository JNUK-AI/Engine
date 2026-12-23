"""Quotient and carry reconstruct the supplied daily volume."""

from z3 import And, Ints

volume, slots = Ints("volume slots")

domain = And(volume >= 0, slots > 1)
claim = volume / slots * slots + volume % slots == volume
witness = volume >= 0
mutant = volume / slots * slots == volume
