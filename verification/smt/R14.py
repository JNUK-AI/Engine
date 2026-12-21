"""Preview stepping and stopping preserve the authored draft."""

from z3 import And, Array, If, IntSort, Ints, Store

draft = Array("draft", IntSort(), IntSort())
entity, observed, change = Ints("entity observed change")
runtime = Store(draft, entity, draft[entity] + change)


def stop(publish):
    return If(publish, runtime, draft)[observed] == draft[observed]


domain = And(entity > 0, observed > 0)
claim = stop(False)
witness = And(entity == observed, change != 0)
mutant = stop(change != 0)
