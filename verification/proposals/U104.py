"""A proxy cannot complete the direct incident count."""

from z3 import And, Ints

required, direct, substitutes = Ints("required direct substitutes")

domain = And(required > direct, direct >= 0, substitutes == required - direct)
claim = direct < required
witness = required >= 0
mutant = direct == required
