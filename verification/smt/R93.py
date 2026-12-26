"""The smaller stable key wins a tie in either enumeration."""

from z3 import If, Ints

a, b = Ints("a b")

domain = a != b
claim = If(a < b, a, b) == If(b < a, b, a)
witness = a < b
# Take the first key without comparing it to the second.
mutant = a == If(b < a, b, a)
