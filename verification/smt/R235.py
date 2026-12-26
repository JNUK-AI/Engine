"""A geometrically coincident inferred asset lacks direct observation authority."""

from z3 import And, Ints

matches, observed = Ints("matches observed")

domain = And(matches == 1, observed == 0)
claim = And(matches == 1, observed != 1)
witness = matches >= 0
# Relax the guard on matches == 1.
mutant_domain = observed == 0
