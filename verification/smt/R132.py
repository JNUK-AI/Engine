"""Two fractional pulses conserve whole volume and the remaining carry."""

from z3 import And, Ints

a, b = Ints("a b")
unit = 1000000
domain = And(a > 0, b > 0)
total = a / unit + (a % unit + b) / unit
carry = (a % unit + b) % unit
claim = total * unit + carry == a + b
witness = And(a == 750000, b == 250000)
mutant = a / unit + b / unit == (a + b) / unit
