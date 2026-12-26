"""A deficient measured bore remains fixed despite a larger permitted candidate."""

from z3 import And, Bool, If, Reals

measured, larger = Reals("measured larger")
fixed = Bool("fixed")
domain = And(fixed, measured > 0, larger > measured)
claim = If(fixed, measured, larger) == measured
witness = larger == measured * 2
# Relax the guard on fixed.
mutant_domain = And(measured > 0, larger > measured)
