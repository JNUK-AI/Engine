"""Equal tick numbers cannot bridge different sessions."""

from z3 import And, Ints

old, fresh, tick = Ints("old fresh tick")

domain = And(old >= 0, fresh > old, tick >= 0)
claim = fresh != old
witness = old >= 0
mutant = fresh == old
