"""An empty relay cannot forward new arrivals immediately."""

from z3 import And, If, Ints

opening, arrival, budget = Ints("opening arrival budget")
domain = And(opening == 0, arrival > 0, budget > 0)
claim = If(opening < budget, opening, budget) == 0
witness = And(arrival == 2, budget == 1)
mutant = If(arrival < budget, arrival, budget) == 0
