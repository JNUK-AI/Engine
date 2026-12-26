"""A cheaper forbidden route cannot lower an eligible route cost."""

from z3 import And, Ints

blocked, eligible = Ints("blocked eligible")

domain = And(blocked >= 0, eligible > blocked)
claim = eligible - blocked > 0
witness = blocked >= 0
# Relax the guard on eligible > blocked.
mutant_domain = And(blocked >= 0, eligible >= blocked)
