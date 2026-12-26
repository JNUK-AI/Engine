"""A closed depression retains all input when its exit is blocked."""

from z3 import And, Bool, If, Int

rain = Int("rain")
blocked = Bool("blocked")

domain = And(rain > 0, blocked)
claim = If(blocked, rain, 0) == rain
witness = rain == 1
# Relax the guard on blocked.
mutant_domain = rain > 0
