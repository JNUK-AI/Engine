"""A rejected replacement preserves the installed revision."""

from z3 import And, If, Ints

prior, proposed, accepted = Ints("prior proposed accepted")

domain = And(prior >= 0, proposed > prior, accepted == 0)
claim = If(accepted == 1, proposed, prior) == prior
witness = prior >= 0
# Relax the guard on accepted == 0.
mutant_domain = And(prior >= 0, proposed > prior)
