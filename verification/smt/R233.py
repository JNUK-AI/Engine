"""An unknown request cannot disappear from a complete census."""

from z3 import And, Ints

known, zero, unknown, total = Ints("known zero unknown total")

domain = And(known >= 0, zero >= 0, unknown > 0, total == known + zero + unknown)
claim = total > known + zero
witness = known >= 0
# Relax the guard on unknown > 0.
mutant_domain = And(known >= 0, zero >= 0, unknown >= 0, total == known + zero + unknown)
