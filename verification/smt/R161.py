"""A derived child retains its parent source identifier."""

from z3 import And, If, Int, Ints, Not

source, child = Ints("source child")

domain = And(source > 0, child > source)
claim = If(child != source, source, child) == source
witness = source == 1
# Derive the parent from consecutive identifiers.
mutant = child - 1 == source
