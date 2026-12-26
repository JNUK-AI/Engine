"""At fixed positive flow a larger area lowers mean velocity."""

from z3 import And, Reals

flow, small, large = Reals("flow small large")

domain = And(flow > 0, small > 0, large > small)
claim = flow / large < flow / small
witness = small == 1
# Relax the guard on flow > 0.
mutant_domain = And(flow >= 0, small > 0, large > small)
