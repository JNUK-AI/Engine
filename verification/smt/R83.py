"""Restored capacity excludes missed steps."""

from z3 import And, Bools, If, Ints

limit, missed = Ints("step_capacity missed_steps")
enabled, present, powered = Bools("enabled present powered")
domain = And(limit > 0, missed > 0)
grant = If(And(enabled, present, powered), limit, 0)
claim = And(grant <= limit, If(And(present, powered, enabled), grant == limit, grant == 0))
witness = And(missed == 3, enabled, present, powered)
mutant = (missed + 1) * grant <= limit
