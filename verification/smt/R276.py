"""A smaller rating below the duty ceiling cannot meet the cycle load."""

from z3 import And, Ints, Not

load, slots, rate = Ints("load slots rate")

domain = And(load > 0, slots > 0, rate >= 0, rate < (load + slots - 1) / slots)
claim = rate * slots < load
witness = load >= 0
# Relax the guard on rate < (load + slots - 1) / slots.
mutant_domain = And(load > 0, slots > 0, rate >= 0, rate <= (load + slots - 1) / slots)
