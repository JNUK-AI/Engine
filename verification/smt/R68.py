"""Equal positions do not join distinct endpoint identities."""

from z3 import And, Ints, Not, Or

a, b, x, y = Ints("a b x y")
domain = And(a != b, x == y)
claim = Not(a == b)
witness = And(a == 1, b == 2)
# Relax the guard on a != b.
mutant_domain = x == y
