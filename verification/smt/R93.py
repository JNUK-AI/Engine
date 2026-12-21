"""The smaller stable key wins a tie in either enumeration."""

from z3 import If, Ints

a, b = Ints("a b")

domain = a != b
claim = If(a < b, a, b) == If(b < a, b, a)
witness = a < b
mutant = a == b
