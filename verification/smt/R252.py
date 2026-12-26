"""A closed section has zero transfer even under reverse head."""

from z3 import And, Ints, Not

opening, reverse = Ints("opening reverse")

domain = And(opening == 0, reverse > 0)
claim = opening * reverse == 0
witness = opening >= 0
# Relax the guard on opening == 0.
mutant_domain = reverse > 0
