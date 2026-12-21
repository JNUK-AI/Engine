"""An unresolved endpoint prevents replacement even when IDs and ports pass."""

from z3 import And, Bools, If, Ints, Not

unique, resolved, compatible = Bools("unique resolved compatible")
old, new = Ints("old new")
domain = And(old != new, Not(resolved))
claim = If(And(unique, resolved, compatible), new, old) == old
witness = And(unique, compatible)
mutant = If(And(unique, compatible), new, old) == old
