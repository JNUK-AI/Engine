"""Sequential outlet grants cannot duplicate excess or discharge a blocked or non-full receiver's offer."""

from z3 import And, Bools, If, Implies, Ints, Not, Or

excess, limit_a, limit_b = Ints("excess limit_a limit_b")
full, open_a, open_b = Bools("full open_a open_b")
domain = And(excess >= 0, limit_a >= 0, limit_b >= 0)
a = If(And(full, open_a), If(excess < limit_a, excess, limit_a), 0)
remaining = excess - a
b = If(And(full, open_b), If(remaining < limit_b, remaining, limit_b), 0)
claim = And(
    a >= 0, b >= 0, a <= limit_a, b <= limit_b, a + b <= excess,
    Implies(Or(Not(full), Not(open_a)), a == 0),
    Implies(Or(Not(full), Not(open_b)), b == 0),
)
witness = And(a > 0, b > 0, a + b == excess)
mutant = a + If(And(full, open_b), If(excess < limit_b, excess, limit_b), 0) <= excess
