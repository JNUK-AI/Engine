"""A shared observation reduces independent sample count."""

from z3 import And, Ints

samples, overlap = Ints("samples overlap")

domain = And(samples >= overlap, overlap > 0)
claim = samples - overlap < samples
witness = samples >= 0
# Relax the guard on overlap > 0.
mutant_domain = And(samples >= overlap, overlap >= 0)
