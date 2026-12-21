"""Interpolation between matching approach anchors reproduces the through grade."""

from z3 import And, Reals

x, length, grade, height = Reals("x length grade height")
end = height + grade * length


def through(run):
    return height + (end - height) * x / run == height + grade * x


domain = And(length > 0, x >= 0, x <= length)
claim = through(length)
witness = And(grade != 0, x > 0, x < length)
mutant = through(length + 1)
