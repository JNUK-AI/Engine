"""Division by the second factor recovers the first exponent after multiplication."""

from z3 import And, Ints

a, b, product = Ints("a b product")
domain = And(product == a + b, a >= -32, a <= 32)
claim = product - b == a
witness = And(a == 1, b == -2)
mutant = product + b == a
