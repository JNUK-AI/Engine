"""Splitting a depth pulse preserves whole volume and remainder."""

from z3 import And, Ints
a, b, d = Ints("a b d")
domain = And(a >= 0, b >= 0, d == 1000000)
claim = And(a/d + (a%d+b)/d == (a+b)/d, (a%d+b)%d == (a+b)%d)
witness = And(a > 0, b > 0)
mutant = a/d + b/d == (a+b)/d
