"""An unresolved patch prevents full sampled coverage."""

from z3 import And, Ints

sample, gap = Ints("sample gap")

domain = And(sample >= 0, gap > 0)
claim = sample < sample + gap
witness = sample >= 0
# Relax the guard on gap > 0.
mutant_domain = And(sample >= 0, gap >= 0)
