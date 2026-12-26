"""Only the measured entry has positive uncertainty in the eight-entry catalogue."""

from z3 import And, If, Ints

index, uncertainty = Ints("index uncertainty")
domain = And(index >= 0, index < 8, uncertainty == If(index < 7, 0, 15))
claim = (uncertainty > 0) == (index == 7)
witness = index == 7
mutant = (uncertainty > 0) == (index >= 6)
