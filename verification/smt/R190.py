"""Dispatch and path limits partition opening stock without double counting."""

from z3 import And, If, Ints

opening, available, limit = Ints("opening available limit")
admitted = If(available < limit, available, limit)
blocked = opening - available
excess = available - admitted

domain = And(opening >= available, available >= 0, limit >= 0)
claim = And(excess >= 0, admitted + blocked + excess == opening)
witness = And(blocked > 0, excess > 0)
mutant = admitted + excess == opening
