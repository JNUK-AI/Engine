"""A depleted reserve leaves positive demand unmet."""

from z3 import And, Ints

request, reserve = Ints("request reserve")

domain = And(request > reserve, reserve >= 0)
claim = request - reserve > 0
witness = request >= 0
# Relax the guard on request > reserve.
mutant_domain = And(request >= reserve, reserve >= 0)
