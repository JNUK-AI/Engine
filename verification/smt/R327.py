"""Every interior event lies strictly between consecutive tick boundaries."""

from z3 import And, Reals

tick, fraction = Reals("tick fraction")
domain = And(tick >= 0, fraction > 0, fraction < 1)
event = (tick + fraction) / 60
claim = And(tick / 60 < event, event < (tick + 1) / 60)
witness = And(tick == 3, 2 * fraction == 1)
mutant_domain = And(tick >= 0, fraction >= 0, fraction <= 1)
