"""Rejected publication preserves prior stock."""

from z3 import And, If, Ints

prior, proposed, confirmed = Ints("prior proposed confirmed")
domain = And(prior >= 0, proposed > prior, confirmed == 0)
claim = If(confirmed == 1, proposed, prior) == prior
witness = And(prior == 2, proposed == 3)
# Relax the guard on confirmed == 0.
mutant_domain = And(prior >= 0, proposed > prior)
