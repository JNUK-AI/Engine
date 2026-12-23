"""Rounding up a non-divisible load covers the required duty."""

from z3 import And, Ints

load, slots = Ints("load slots")

domain = And(load > 0, slots > 1, load % slots > 0)
claim = ((load + slots - 1) / slots) * slots >= load
witness = load >= 0
mutant = (load / slots) * slots >= load
