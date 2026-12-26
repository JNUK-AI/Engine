"""A retained edge volume cannot also be counted as an exit."""

from z3 import And, Ints

water, held = Ints("water held")

domain = And(water >= held, held > 0)
claim = water - held < water
witness = water >= 0
# Relax the guard on held > 0.
mutant_domain = And(water >= held, held >= 0)
