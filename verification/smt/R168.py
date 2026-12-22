"""A computed child cannot discard an unresolved parent."""

from z3 import And, Bools, Not

resolved, versioned = Bools("resolved versioned")

domain = Not(resolved)
claim = Not(And(resolved, versioned))
witness = versioned
mutant = Not(versioned)
