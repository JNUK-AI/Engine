"""A missing selection returns the Earth identity independent of the previous session."""

from z3 import And, Bool, If, Ints, Not

present = Bool("present")
previous, requested = Ints("previous requested")
domain = And(Not(present), previous >= 0, requested >= 0)
claim = If(present, requested, 0) == 0
witness = previous > 0
mutant = If(present, requested, previous) == 0
