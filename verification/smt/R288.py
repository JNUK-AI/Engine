"""A confirmed intake posts once after the opening feed debit."""

from z3 import And, Ints

opening, debit, intake = Ints("opening debit intake")

domain = And(opening >= debit, debit >= 0, intake >= 0)
claim = opening - debit + intake + debit == opening + intake
witness = And(intake > 0, opening >= 0)
mutant = opening - debit + intake + debit == opening + 2 * intake
