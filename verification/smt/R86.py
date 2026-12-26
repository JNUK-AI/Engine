"""An inspection with no advance keeps the completed step number unchanged."""

from z3 import And, Ints

step, advance = Ints("step advance")
domain = And(step >= 0, advance == 0)
claim = step + advance == step
witness = step > 0
# Relax the guard on advance == 0.
mutant_domain = step >= 0
