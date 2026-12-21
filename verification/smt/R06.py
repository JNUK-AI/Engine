"""A failed candidate load preserves both live world and revision."""

from z3 import And, Bools, If, Implies, Ints, Not, Or

world, candidate, revision = Ints("world candidate revision")
parsed, references, acyclic = Bools("parsed references acyclic")


def atomic(commit):
    active = If(commit, candidate, world)
    version = If(commit, revision + 1, revision)
    return Implies(
        Or(Not(parsed), Not(references), Not(acyclic)), And(active == world, version == revision)
    )


domain = And(revision >= 0, world != candidate)
claim = atomic(And(parsed, references, acyclic))
witness = And(parsed, references, Not(acyclic))
mutant = atomic(And(parsed, references))
