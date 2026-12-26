"""Partition of overlapping wall intervals preserves union length."""

from z3 import And, Reals

a, b, c, d = Reals("a b c d")


# Interleaved wall intervals [a,c) and [b,d) share [b,c).
def partition(cut):
    return (cut - a) + (d - b) == d - a


domain = And(a < b, b <= c, c < d)
claim = partition(b)
witness = And(b < c, d - c > c - b)
mutant = partition(c)
