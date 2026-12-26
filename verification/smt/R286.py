"""An altered direct parent cannot satisfy its original pin."""

from z3 import And, Ints

pin, actual = Ints("pin actual")

domain = And(pin >= 0, actual > pin)
claim = pin != actual
witness = pin >= 0
# Relax the guard on actual > pin.
mutant_domain = And(pin >= 0, actual >= pin)
