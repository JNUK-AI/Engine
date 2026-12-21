"""Treatment grants respect both stores and throughput, conserve volume and vanish when disabled."""

from z3 import And, Bool, If, Implies, Ints, Not

stock, output, capacity, limit = Ints("stock output capacity limit")
enabled = Bool("enabled")
domain = And(stock >= 0, output >= 0, capacity >= output, limit >= 0)
space = capacity - output
eligible = If(stock < space, stock, space)
grant = If(enabled, If(eligible < limit, eligible, limit), 0)
remaining = stock - grant
closing = output + grant
claim = And(
    grant >= 0, grant <= limit, remaining >= 0, closing <= capacity,
    remaining + closing == stock + output, Implies(Not(enabled), grant == 0)
)
witness = And(enabled, stock > limit, space > limit, limit > 0)
mutant = output + If(enabled, If(stock < limit, stock, limit), 0) <= capacity
