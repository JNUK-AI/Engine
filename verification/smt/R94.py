"""A failed digest check blocks replacement even with a valid schema."""

from z3 import And, Bools, Not

digest, schema = Bools("digest schema")

domain = And(schema, Not(digest))
claim = Not(And(schema, digest))
witness = schema
# Relax the guard on Not(digest).
mutant_domain = schema
