"""Forward station distance stays within one circuit across a closed ring seam."""

from z3 import And, If, Or, Reals

start, end, length = Reals("start end length")


def circuit(delta):
    return And(delta >= 0, delta < length, Or(start + delta == end, start + delta == length + end))


domain = And(start >= 0, start < length, end >= 0, end < length)
claim = circuit(If(end < start, end + length - start, end - start))
witness = end < start
mutant = circuit(end - start)
