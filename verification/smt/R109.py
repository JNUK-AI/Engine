"""Greater route loss reduces residual pressure head."""

from z3 import And, Reals

head, elevation, small, large = Reals("head elevation small large")

domain = And(small >= 0, large > small)
claim = head - elevation - large < head - elevation - small
witness = head > elevation
# Relax the guard on large > small.
mutant_domain = And(small >= 0, large >= small)
