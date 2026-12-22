"""A rejected trial preserves both return carry and clock."""

from z3 import And, Bool, If, Ints, Not

commit = Bool("commit")
tick, carry, candidate = Ints("tick carry candidate")
nextTick = If(commit, tick + 1, tick)
nextCarry = If(commit, candidate, carry)

domain = And(Not(commit), tick >= 0, carry >= 0, carry < 10000, candidate >= 0, candidate < 10000)
claim = And(nextTick == tick, nextCarry == carry)
witness = candidate != carry
mutant = candidate == carry
