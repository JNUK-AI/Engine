"""Reversing a rising span negates its elevation change."""

from z3 import And, Reals

a, b = Reals("a b")
domain = b >= a
claim = a - b == -(b - a)
witness = And(b > a, b - a == 4)
mutant = b - a == -(b - a)
