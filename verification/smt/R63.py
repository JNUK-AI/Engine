"""Edge furniture leaves the minimum clear pedestrian width."""

from z3 import And, Implies, Reals

width, depth, setback, minimum = Reals("width depth setback minimum")


def place(required):
    return Implies(width >= required, width - setback - depth >= minimum)


domain = And(depth > 0, minimum > 0, setback >= 0)
claim = place(minimum + depth + setback)
witness = width == minimum + depth + setback
mutant = place(minimum + depth)
