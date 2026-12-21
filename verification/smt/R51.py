"""Unshared or excluded plots cannot produce a context divider."""

from z3 import And, Bools, Implies, Ints, Not

owners, supported = Ints("owners supported")
matching, excluded = Bools("matching excluded")


def context(minimum):
    selected = And(owners >= minimum, matching, Not(excluded), supported == owners)
    return Implies(selected, And(owners == 2, supported == 2, Not(excluded)))


domain = And(owners >= 0, owners <= 2, supported >= 0, supported <= owners)
claim = context(2)
witness = And(owners == 2, supported == 2, matching, Not(excluded))
mutant = context(1)
