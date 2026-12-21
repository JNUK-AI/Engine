"""Ceiling division of a run into panels respects the maximum panel length."""

from z3 import And, Ints

length, limit = Ints("length_mm limit_mm")


def panels(count):
    return And(count > 0, length <= count * limit, (count - 1) * limit < length)


domain = And(length > 0, limit > 0)
claim = panels((length + limit - 1) / limit)
witness = And(length > limit, length % limit != 0)
mutant = panels(length / limit)
