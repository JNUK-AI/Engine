"""Product reservation cannot exceed opening headroom."""

from z3 import And, If, Ints

ratedFeed, productRoom = Ints("ratedFeed productRoom")
grant = If(ratedFeed <= productRoom, ratedFeed, productRoom)

domain = And(ratedFeed >= 0, productRoom >= 0)
claim = And(grant <= ratedFeed, grant <= productRoom)
witness = ratedFeed == productRoom
mutant = ratedFeed <= productRoom
