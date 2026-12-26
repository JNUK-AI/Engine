"""Rejecting a proposed update preserves the opening balance."""

from z3 import And, If, Ints

opening, proposed, valid = Ints("opening proposed valid")

domain = And(opening > 0, proposed > opening, valid == 0)
claim = If(valid == 1, proposed, opening) == opening
witness = opening == 1
# Relax the guard on valid == 0.
mutant_domain = And(opening > 0, proposed > opening)
