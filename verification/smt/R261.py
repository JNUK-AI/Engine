"""An unpumped inflow increases stored sewage when no exit is available."""

from z3 import And, Ints

opening, inflow = Ints("opening inflow")

domain = And(opening >= 0, inflow > 0)
claim = opening + inflow > opening
witness = opening >= 0
# Relax the guard on inflow > 0.
mutant_domain = And(opening >= 0, inflow >= 0)
