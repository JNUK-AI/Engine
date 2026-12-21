"""The centred second difference vanishes on a constant road grade."""

from z3 import Reals

height, slope, station, step = Reals("height slope station step")


def sample(x):
    return height + slope * x


def second_difference(right):
    return sample(station - step) - 2 * sample(station) + sample(right) == 0


domain = step > 0
claim = second_difference(station + step)
witness = slope < 0
mutant = second_difference(station + 2 * step)
