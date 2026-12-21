"""A valid narrowing has exactly one yielding end and a clear opening."""

from z3 import And, Bools, If, Implies, Not, Or, Reals, Xor

a, b = Bools("yield_a yield_b")
clearance, required = Reals("clearance required")
count = If(a, 1, 0) + If(b, 1, 0)


def validate(priority):
    return Implies(And(priority, clearance >= required), And(count == 1, clearance > 0))


domain = required > 0
claim = validate(Xor(a, b))
witness = And(a, Not(b), clearance == required)
mutant = validate(Or(a, b))
