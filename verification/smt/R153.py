"""A residual above tolerance cannot authorise a solve commit."""

from z3 import And, Not, Reals

residual, tolerance = Reals("residual tolerance")

domain = And(tolerance >= 0, residual > tolerance)
claim = Not(residual <= tolerance)
witness = tolerance > 0
mutant = residual <= tolerance
