"""A sampled sag limit keeps each conductor at least 4.5 metres above ground."""

from z3 import And, If, Q, Reals

t, chord, ground, requested = Reals("t chord ground requested")
factor = 4 * t * (1 - t)


def clearance(buffer):
    limit = (chord - ground - buffer) / factor
    sag = If(limit < requested, limit, requested)
    return chord - sag * factor - ground >= Q(9, 2)


domain = And(t > 0, t < 1, requested >= 0, chord - ground >= Q(455, 100))
claim = clearance(Q(455, 100))
witness = And(t == Q(1, 2), requested > chord - ground)
mutant = clearance(4)
