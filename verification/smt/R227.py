"""Equal opposite class errors cannot satisfy per-class balance."""

from z3 import And, Ints, Not

a, b = Ints("a b")

domain = And(a != 0, b == -a)
claim = Not(And(a == 0, b == 0))
witness = a == 1
# Relax the guard on a != 0.
mutant_domain = b == -a
