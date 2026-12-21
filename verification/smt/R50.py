"""A centred island with sufficient carriageway width preserves both lane clearances."""

from z3 import And, Implies, Reals

width, island, lane = Reals("width island lane")


def fits(required):
    left = (width - island) / 2
    right = width - island - left
    return Implies(width >= required, And(left >= lane, right >= lane))


domain = And(width > 0, island > 0, lane > 0)
claim = fits(2 * lane + island)
witness = width == 2 * lane + island
mutant = fits(2 * lane)
