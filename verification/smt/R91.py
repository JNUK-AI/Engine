"""An inclusive interval retains both endpoints and excludes values above its maximum."""

from z3 import And, Not, Reals

low, high, above = Reals("low high above")
domain = And(low < high, high < above)


def accepted(value):
    return And(low <= value, value <= high)


claim = And(accepted(low), accepted(high), Not(accepted(above)))
witness = low == 0
# Relax the guard on high < above.
mutant_domain = And(low < high, high <= above)
