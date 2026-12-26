"""A location observation alone cannot verify a rating."""

from z3 import And, Bools, If, Not

location, rating, calculated, proposed, default = Bools("location rating calculated proposed default")
unknown, surveyed, derived, inferred, assumed = range(5)
basis = If(rating, surveyed, If(calculated, derived, If(proposed, inferred, If(default, assumed, unknown))))
domain = And(location, Not(rating))
claim = And(
    basis != surveyed,
    (basis == unknown) == And(Not(calculated), Not(proposed), Not(default)),
    (basis == assumed) == And(default, Not(calculated), Not(proposed)),
)
witness = And(default, Not(calculated), Not(proposed))
# Relax the guard on Not(rating).
mutant_domain = location
