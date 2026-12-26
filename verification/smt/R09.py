"""A viewport-only sample change preserves every authored field and the undo depth."""

from z3 import And, Array, If, IntSort, Ints, Not, Or, Store

viewport, requested, field, depth = Ints("viewport requested field depth")
# Slot zero belongs to the viewport. Authored slots start at one.
state = Array("state", IntSort(), IntSort())


def select(slot):
    after = Store(state, slot, requested)
    changed = after[field] != state[field]
    return And(after[0] == requested, Not(changed), If(changed, depth + 1, depth) == depth)


domain = And(
    Or(requested == 2, requested == 4, requested == 8),
    state[0] == viewport,
    viewport != requested,
    field > 0,
    depth >= 0,
)
claim = select(0)
witness = And(viewport == 4, requested == 8)
# Relax the guard on field > 0.
mutant_domain = And(
    Or(requested == 2, requested == 4, requested == 8),
    state[0] == viewport,
    viewport != requested,
    field >= 0,
    depth >= 0,
)
