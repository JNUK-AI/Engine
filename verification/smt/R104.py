"""Equal costs select the same smallest first differing key in either order."""

from z3 import And, If, Ints

a, b, left, right = Ints("a b left right")
domain = And(left == right, left > 0, a < b)
claim = And(If(a < b, a, b) == a, If(b < a, b, a) == a)
witness = a == 1
mutant = If(right <= left, b, a) == a
