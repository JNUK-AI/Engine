"""Retained and exported water equal the pre-stream volume."""

from z3 import And, Ints

opening, exported = Ints("opening exported")

domain = And(opening > exported, exported >= 0)
claim = opening - exported + exported == opening
witness = And(exported > 0, exported == 1)
mutant = opening - exported == opening
