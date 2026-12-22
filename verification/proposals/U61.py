"""Returned and consumed volumes partition committed delivery."""

from z3 import And, Ints

delivered, returned = Ints("delivered returned")
consumed = delivered - returned

domain = And(delivered >= returned, returned >= 0)
claim = And(consumed >= 0, consumed + returned == delivered)
witness = delivered > returned
mutant = consumed == delivered
