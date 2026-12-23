"""A central estimate is bounded by the ordered endpoints."""

from z3 import And, Ints

low, mid, high = Ints("low mid high")

domain = And(low >= 0, low <= mid, mid <= high)
claim = And(high >= low, mid <= high)
witness = low >= 0
mutant = high > mid
