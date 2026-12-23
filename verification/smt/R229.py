"""Two accepted trials require distinct child processes and complete timings."""

from z3 import And, Bool, Implies, Ints

a, b, count, expected = Ints("a b count expected")
loaded = Bool("loaded")
domain = And(a > 0, b > 0, count >= 0, expected > 0)
accepted = And(a != b, count == expected, loaded)
claim = Implies(accepted, And(a != b, count > 0, loaded))
witness = accepted
mutant = Implies(And(count == expected, loaded), a != b)
