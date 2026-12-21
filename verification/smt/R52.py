"""A linear panel transition stays between the two surveyed end heights."""

from z3 import Abs, And, Reals

a, b, station, length = Reals("a b station length")


def transition(t):
    value = a + t * (b - a)
    return And(Abs(value - a) <= Abs(b - a), Abs(value - b) <= Abs(b - a))


domain = And(length > 0, station >= 0, station <= length)
claim = transition(station / length)
witness = And(a > b, station > 0, station < length)
mutant = transition(2 * station / length)
