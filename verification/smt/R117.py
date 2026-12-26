"""An active backup retains connectivity after a primary closure."""

from z3 import And, Bools, Not, Or

primary, backup, active = Bools("primary backup active")

domain = And(Not(primary), backup, active)
claim = And(active, Or(primary, backup))
witness = backup
# Relax the guard on backup.
mutant_domain = And(Not(primary), active)
