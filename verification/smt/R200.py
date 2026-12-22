"""Inactive or full patches leave the requested opening stock untouched."""

from z3 import And, Bool, If, Implies, Ints, Not, Or
active = Bool("active")
stock, room = Ints("stock room")
grant = If(active, If(room < stock, room, stock), 0)
domain = And(stock >= 0, room >= 0)
claim = Implies(Or(Not(active), room == 0), stock-grant == stock)
witness = And(active, stock > 0, room > 0)
mutant = grant == stock
