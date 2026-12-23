"""Splitting scaled precipitation preserves whole volume with carry."""

from z3 import And, Ints, Not

first, second = Ints("first second")

domain = And(first >= 0, second >= 0)
claim = first / 1000000 + (first % 1000000 + second) / 1000000 == (first + second) / 1000000
witness = first >= 0
mutant = first / 1000000 + second / 1000000 == (first + second) / 1000000
