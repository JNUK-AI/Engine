"""A failed digest check blocks replacement even with a valid schema."""

from z3 import And, Bools, Not

digest, schema = Bools("digest schema")

domain = And(schema, Not(digest))
claim = Not(And(schema, digest))
witness = schema
mutant = Not(schema)
