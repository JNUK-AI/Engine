"""Removing a branch excess before the trunk prevents double counting."""

from z3 import And, Reals

a, b, branch, trunk = Reals("a b branch trunk")
domain = And(a >= branch, branch > 0, b > 0, trunk > 0, trunk < branch + b)
rejected = a - branch
claim = rejected + (branch + b - trunk) + trunk == a + b
witness = And(a > branch, a == b)
mutant = rejected + (a + b - trunk) + trunk == a + b
