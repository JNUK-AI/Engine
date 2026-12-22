"""A raw feed cannot reach potable storage by an ordinary transfer."""

from z3 import And, Bools, Implies, Not, Or

raw, potable, stage = Bools("raw potable stage")

domain = And(raw,potable)
claim = Implies(Or(Not(raw),stage),stage)
witness = stage
mutant = Not(stage)
