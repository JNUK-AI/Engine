"""Two grants drawn from one remaining quota cannot exceed it."""

from z3 import And, Ints, Not

quota, first, second = Ints("quota first second")

domain = And(quota >= 0, first >= 0, first <= quota, second >= 0, second <= quota - first)
claim = first + second <= quota
witness = quota >= 0
mutant = first + second < quota
