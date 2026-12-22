"""The last representable unit fits but one more must be rejected."""

from z3 import And, Ints

opening, amount = Ints("opening amount")
maximum = 2**63 - 1

domain = And(opening >= 0, opening <= maximum, amount >= 0)
claim = (amount <= maximum - opening) == (opening + amount <= maximum)
witness = opening + amount == maximum
mutant = (amount <= maximum - opening + 1) == (opening + amount <= maximum)
