"""A recession without new rain retains the unexported balance."""

from z3 import And, Ints

opening, loss = Ints("opening loss")

domain = And(opening > loss, loss >= 0)
claim = opening - loss > 0
witness = opening >= 0
# Relax the guard on opening > loss.
mutant_domain = And(opening >= loss, loss >= 0)
