"""A reserved generated ID cannot be admitted even when nonzero."""

from z3 import And, Ints, Not, Or

candidate, reserved = Ints("candidate reserved")
domain = And(candidate > 0, candidate == reserved)
claim = Not(And(candidate > 0, candidate != reserved))
witness = candidate == 1
# Relax the guard on candidate == reserved.
mutant_domain = And(candidate > 0, Or(candidate == reserved, (candidate) == (reserved) + 1))
