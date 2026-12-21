"""Connected and disconnected requests reconcile at the signed volume limit."""

from z3 import And, Ints

connected, missing = Ints("connected missing")
limit = 2**63 - 1
domain = And(connected >= 0, missing > 0, connected <= limit - missing)
claim = And(connected + missing <= limit, connected + missing - connected == missing)
witness = connected + missing == limit
mutant = connected == connected + missing
