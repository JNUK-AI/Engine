"""A reserve and an initial deficit both contribute to required stock."""

from z3 import And, Ints

reserve, deficit = Ints("reserve deficit")

domain = And(reserve > 0, deficit > 0)
required = reserve + deficit
claim = And(required - deficit == reserve, required > deficit)
witness = reserve == 1
# Relax the guard on reserve > 0.
mutant_domain = And(reserve >= 0, deficit > 0)
