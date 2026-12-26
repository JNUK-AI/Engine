"""An explicit crossing on different levels cannot form a junction."""

from z3 import And, Bool, Ints, Not

a, b = Ints("a b")
crossing = Bool("crossing")

domain = And(a != b, crossing)
claim = Not(And(crossing, a == b))
witness = crossing
# Relax the guard on a != b.
mutant_domain = crossing
