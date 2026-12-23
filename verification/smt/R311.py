"""One regional revision increases the core revision count by one."""

from z3 import And, Ints

core, regional = Ints("core regional")
domain = And(core == 4, regional == 1)
claim = core + regional == 5
witness = And(core == 4)
mutant = core == 5
