"""A successful restart requires the opening state."""

from z3 import And, Bool, If, Ints

restart = Bool("restart")
opening, stock, ticks, pending = Ints("opening stock ticks pending")
next_stock = If(restart, opening, stock)
next_tick = If(restart, 0, ticks)
next_queue = If(restart, 0, pending)

domain = And(restart, opening >= 0, stock >= 0, ticks > 0, pending >= 0)
claim = And(next_stock == opening, next_tick == 0, next_queue == 0)
witness = pending > 0
mutant = And(next_stock == opening, next_tick == 0, pending == 0)
