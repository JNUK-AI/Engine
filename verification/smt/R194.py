"""A blocked or cross-level edge cannot convey water."""

from z3 import And, Bools, Implies, Not
blocked, same, linked = Bools("blocked same linked")
allowed = And(linked, same, Not(blocked))
domain = linked
claim = Implies(allowed, And(same, Not(blocked)))
witness = allowed
mutant = Implies(same, Not(blocked))
