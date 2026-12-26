"""Processing opening stock preserves the new arrival."""

from z3 import And, Ints

opening, debit, delivery = Ints("opening debit delivery")
closing = opening - debit + delivery
domain = And(opening >= debit, debit >= 0, delivery >= 0)
claim = closing - (opening - debit) == delivery
witness = And(delivery > 0, And(opening == debit, delivery == 2))
mutant = closing == opening - debit + 2 * delivery
