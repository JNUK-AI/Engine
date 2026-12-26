"""A nonnegative increment above remaining signed capacity overflows."""

from z3 import And, Ints

total, delta = Ints("total delta")

domain = And(total >= 0, total <= 9223372036854775807, delta > 9223372036854775807 - total)
claim = total + delta > 9223372036854775807
witness = delta == 1
# Relax the guard on delta > 9223372036854775807 - total.
mutant_domain = And(total >= 0, total <= 9223372036854775807, delta >= 9223372036854775807 - total)
