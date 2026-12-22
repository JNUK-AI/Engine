"""Installed gain equal to rise plus rated loss meets the required head."""

from z3 import And, Ints

gain, rise, loss = Ints("gain rise loss")

domain = And(rise >= 0, loss > 0, gain == rise + loss)
claim = gain >= rise + loss
witness = rise > 0
mutant = gain > rise + loss
