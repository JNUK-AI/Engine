"""A positive cycle surplus raises the next opening stock."""

from z3 import And, Ints

opening, received, processed = Ints("opening received processed")

domain = And(opening >= 0, received > processed, processed >= 0)
claim = opening + received - processed > opening
witness = opening >= 0
# Relax the guard on received > processed.
mutant_domain = And(opening >= 0, received >= processed, processed >= 0)
