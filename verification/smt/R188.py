"""Installed gain equal to rise plus rated loss meets the required head."""

from z3 import And, Ints, Or

gain, rise, loss = Ints("gain rise loss")

domain = And(rise >= 0, loss > 0, gain == rise + loss)
claim = gain >= rise + loss
witness = rise > 0
# Relax the guard on gain == rise + loss.
mutant_domain = And(rise >= 0, loss > 0, Or(gain == rise + loss, (gain) == (rise + loss) - 1))
