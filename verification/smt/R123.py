"""Inside the hysteresis band the prior running command persists."""

from z3 import And, Bool, If, Ints

low, high, level = Ints("low high level")
running = Bool("running")

domain = And(low < level, level < high, running)
claim = If(level >= high, True, If(level <= low, False, running))
witness = running
# Relax the guard on low < level.
mutant_domain = And(low <= level, level < high, running)
