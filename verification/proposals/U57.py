"""A same-tick return is unavailable to the opening inlet."""

from z3 import And, Ints

opening, returned = Ints("opening returned")
closing = opening + returned

domain = And(opening >= 0, returned > 0)
claim = closing - returned == opening
witness = opening == 0
mutant = closing == opening
