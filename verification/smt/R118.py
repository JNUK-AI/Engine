"""A previously disconnected consumer is absent from the incremental outage set."""

from z3 import And, Bools, Not

before, after = Bools("before after")
domain = And(Not(before), Not(after))
claim = Not(And(before, Not(after)))
witness = Not(after)
mutant = Not(Not(after))
