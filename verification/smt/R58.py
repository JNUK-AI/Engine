"""A sign offset beyond the lane edge remains clear including its half width."""

from z3 import And, Reals

edge, width, margin = Reals("edge width margin")


def clear(offset):
    centre = edge + margin + offset
    return centre - width / 2 >= edge + margin


domain = And(width > 0, margin >= 0)
claim = clear(width / 2)
witness = margin > 0
# Place the centre at the margin but omit the sign half-width.
centre = edge + margin
mutant = centre - width / 2 >= edge
