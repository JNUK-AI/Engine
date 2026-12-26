"""A split across workers preserves the total for independent disjoint balances."""

from z3 import And, Ints

a, b, x, y = Ints("a b x y")
domain = And(a >= x, b >= y, x > 0, y >= 0)
claim = (a - x) + (b - y) == a + b - (x + y)
witness = And(y > 0, a == x)
mutant = (a - x) + b == a + b - (x + y)
