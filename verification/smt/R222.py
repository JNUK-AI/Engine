"""Matching membership cannot authorise changed bytes."""

from z3 import And, BoolVal, Bools, Implies

membership, digest = Bools("membership digest")
accepted = And(membership, digest)

domain = BoolVal(True)
claim = Implies(accepted, digest)
witness = accepted
mutant = Implies(membership, digest)
