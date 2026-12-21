"""A duplicate registration cannot replace an existing binding."""

from z3 import And, Array, If, IntSort, Ints, Store

registry = Array("registry", IntSort(), IntSort())
key, other, value = Ints("key other value")


def preserves(permit):
    updated = If(permit, Store(registry, key, value), registry)
    return And(
        updated[other] == registry[other], updated[key] == If(registry[key] == 0, value, registry[key])
    )


domain = And(value > 0, key != other, registry[key] >= 0)
claim = preserves(registry[key] == 0)
witness = And(registry[key] > 0, registry[key] != value)
mutant = preserves(registry[key] <= 1)
