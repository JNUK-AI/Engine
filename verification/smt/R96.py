"""A failed write retains the previously published revision."""

from z3 import And, Bools, If, Ints, Not

prior, candidate = Ints("prior candidate")
valid, written = Bools("valid written")
domain = And(prior != candidate, valid, Not(written))
claim = If(And(valid, written), candidate, prior) == prior
witness = prior == 1
# Relax the guard on Not(written).
mutant_domain = And(prior != candidate, valid)
