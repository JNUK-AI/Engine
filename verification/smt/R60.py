"""A transverse give-way row fits inside its assigned lane with equal end margins."""

from z3 import And, Or, Reals

low, high, row = Reals("low high row")


def paint(left):
    right = left + row
    return And(left >= low, right <= high, left - low == high - right)


domain = And(row > 0, high - low >= row)
claim = paint((low + high - row) / 2)
witness = high - low > row
# Relax the guard on high - low >= row.
mutant_domain = And(row > 0, Or(high - low >= row, (high - low) == (row) - 1))
