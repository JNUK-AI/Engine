"""Unadmitted offers leave the finite budget available."""

from z3 import And, Ints, Not

budget, offer, admitted = Ints("budget offer admitted")

domain = And(budget >= offer, offer > admitted, admitted >= 0)
claim = budget - admitted > budget - offer
witness = budget >= 0
# Relax the guard on offer > admitted.
mutant_domain = And(budget >= offer, offer >= admitted, admitted >= 0)
