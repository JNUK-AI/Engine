"""An accepted sum has the same exponent on every input axis."""

from z3 import Abs, And, Ints, Sum

left = Ints("l m t i k n j")
right = Ints("a b c d e f g")
errors = [Abs(a - b) for a, b in zip(left, right)]
domain = Sum(errors) == 0
claim = And(*[a == b for a, b in zip(left, right)])
witness = left[2] == -1
mutant_domain = Sum(errors[:6]) == 0
