"""A restart restores authored stock independently of the preceding live balance."""

from z3 import And, Bool, If, Reals

initial, live = Reals("initial live")
restart = Bool("restart")
domain = And(initial >= 0, live >= 0, restart)
claim = If(restart, initial, live) == initial
witness = live != initial
mutant = live == initial
