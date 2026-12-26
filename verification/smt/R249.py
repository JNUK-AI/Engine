"""A small residual cannot excuse an iteration overrun."""

from z3 import And, Ints, Not

steps, budget, residual = Ints("steps budget residual")

domain = And(budget > 0, steps > budget, residual == 0)
claim = Not(And(steps <= budget, residual == 0))
witness = steps >= 0
# Relax the guard on steps > budget.
mutant_domain = And(budget > 0, steps >= budget, residual == 0)
