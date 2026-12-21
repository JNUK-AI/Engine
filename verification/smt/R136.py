"""Returned stock cannot increase opening capture availability."""

from z3 import And, If, Ints

opening, returned, rating = Ints("opening returned rating")
domain = And(opening >= 0, returned > 0, rating > 0)
captured = If(opening < rating, opening, rating)
claim = opening - captured + returned >= returned
witness = And(opening == 0, captured == 0)
mutant = If(opening + returned < rating, opening + returned, rating) <= opening
