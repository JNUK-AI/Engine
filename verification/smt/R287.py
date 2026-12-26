"""A rejected step leaves the committed clock unchanged."""

from z3 import And, Ints

tick, committed = Ints("tick committed")

domain = And(tick >= 0, committed == 0)
claim = tick + committed == tick
witness = tick >= 0
# Relax the guard on committed == 0.
mutant_domain = tick >= 0
