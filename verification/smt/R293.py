"""A proxy cannot complete the direct incident count."""

from z3 import And, Ints

required, direct, substitutes = Ints("required direct substitutes")
domain = And(direct >= 0, substitutes > 0, required == direct + substitutes)
claim = direct < required
witness = And(direct == 7, substitutes == 1)
# Relax the guard on substitutes > 0.
mutant_domain = And(direct >= 0, substitutes >= 0, required == direct + substitutes)
