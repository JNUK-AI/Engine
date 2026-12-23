"""A second inlet exceeds the single owner limit."""

from z3 import And, Ints

local, relay, external = Ints("local relay external")
domain = And(local == 1, relay >= 0, external >= 0, relay + external > 0)
claim = local + relay + external > 1
witness = And(relay == 1, external == 0)
mutant = local + external > 1
