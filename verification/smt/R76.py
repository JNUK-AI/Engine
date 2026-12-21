"""Pump grants respect source, receiving space and rating, and vanish without permission or positive net head."""

from z3 import And, Bools, If, Or, Reals

stock, free, rating, gain, rise = Reals("intake free rated_step gain head_rise")
enabled, available = Bools("enabled available")
domain = And(stock >= 0, free >= 0, rating >= 0, gain >= 0)
permitted = And(enabled, available, gain > rise)
budget = If(stock < free, stock, free)
grant = If(permitted, If(budget < rating, budget, rating), 0)
claim = And(grant >= 0, grant <= stock, grant <= free, grant <= rating, Or(permitted, grant == 0))
witness = And(permitted, stock > rating, free > 0, free < rating)
mutant = If(permitted, If(stock < rating, stock, rating), 0) <= free
