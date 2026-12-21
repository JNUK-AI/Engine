"""Commit, undo and redo preserve the combined depth bound and a changed commit clears redo."""

from z3 import And, If, Implies, Ints

past, future, op = Ints("past future op")
undo = And(op == 1, past > 0)
redo = And(op == 2, future > 0)


def bounded(cap):
    p = If(op == 0, If(past < cap, past + 1, past), If(undo, past - 1, If(redo, past + 1, past)))
    f = If(op == 0, 0, If(undo, future + 1, If(redo, future - 1, future)))
    return And(p >= 0, f >= 0, p + f <= 64, Implies(op == 0, f == 0))


domain = And(past >= 0, future >= 0, past + future <= 64, op >= 0, op <= 2)
claim = bounded(64)
witness = And(op == 0, future > 0)
mutant = bounded(65)
