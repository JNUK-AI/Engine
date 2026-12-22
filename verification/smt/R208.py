"""One due offer partitions into admission and expiry with no residual."""

from z3 import And, If, Ints

due, space = Ints("due space")
accepted = If(space < due, space, due)
expired = due - accepted

domain = And(due > 0, space >= 0)
claim = And(expired >= 0, due - accepted - expired == 0)
witness = And(space > 0, space < due)
mutant = due == accepted
