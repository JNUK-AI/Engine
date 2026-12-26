"""A footprint exclusion alone prevents traversal despite an open crossing."""

from z3 import And, Bools, Not, Or

barrier, footprint, crossing = Bools("barrier footprint crossing")
domain = And(Not(barrier), footprint, Not(crossing))
traversable = Not(Or(barrier, footprint, crossing))
claim = Not(traversable)
witness = footprint
# Relax the guard on footprint.
mutant_domain = And(Not(barrier), Not(crossing))
