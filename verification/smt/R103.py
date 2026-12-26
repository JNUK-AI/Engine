"""A cheaper blocked route cannot displace an eligible detour."""

from z3 import And, Bool, If, Reals

cheap, detour = Reals("cheap detour")
blocked = Bool("blocked")

domain = And(cheap >= 0, cheap < detour, blocked)
claim = If(blocked, detour, cheap) == detour
witness = cheap > 0
# Relax the guard on blocked.
mutant_domain = And(cheap >= 0, cheap < detour)
