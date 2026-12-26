"""A measured bowl profile retains relative elevation under vertical translation."""

from z3 import Reals

bottom, lip, datum = Reals("bottom lip datum")


def preserves(surface):
    return surface - (bottom + datum) == lip - bottom


domain = lip > bottom
claim = preserves(lip + datum)
witness = datum != 0
# Leave the lip in the old vertical datum.
mutant = preserves(lip)
