"""Nearest visible depth selection is independent of submission order for distinct depths."""

from z3 import And, Bools, If, Implies, Ints, Not, Or

a, b, da, db = Ints("id_a id_b depth_a depth_b")
va, vb = Bools("visible_a visible_b")


def pick(first, second, d1, d2, v1, v2, depth_test):
    base = If(v1, first, 0)
    return If(And(v2, Or(Not(v1), Not(depth_test), d2 < d1)), second, base)


def correct(test):
    ab = pick(a, b, da, db, va, vb, test)
    ba = pick(b, a, db, da, vb, va, test)
    return And(ab == ba, (ab == 0) == Not(Or(va, vb)), Implies(And(va, vb), ab == If(da < db, a, b)))


domain = And(a > 0, b > 0, a != b, da != db, da >= 0, db >= 0)
claim = correct(True)
witness = And(va, vb, da < db)
mutant = correct(False)
