"""Surcharge and rejection partition overflow after available space is filled."""

from z3 import And, If, Ints

arrival, space, limit = Ints("arrival space limit")
stored = If(arrival < space, arrival, space)
overflow = arrival - stored
relief = If(overflow < limit, overflow, limit)
rejected = overflow - relief

domain = And(arrival >= 0, space >= 0, limit >= 0)
claim = And(rejected >= 0, stored + relief + rejected == arrival)
witness = And(relief > 0, rejected > 0)
mutant = stored + relief == arrival
