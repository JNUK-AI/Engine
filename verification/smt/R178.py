"""A repeated net deficit cannot restore the opening stock."""

from z3 import And, Ints

opening,refill,demand = Ints("opening refill demand")

domain = And(opening>=demand,demand>refill,refill>=0)
claim = opening-demand+refill < opening
witness = refill>0
# Relax the guard on demand > refill.
mutant_domain = And(opening >= demand, demand >= refill, refill >= 0)
