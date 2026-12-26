"""Connected and disconnected requests reconcile at the signed volume limit."""

from z3 import And, Ints, Or

connected, missing = Ints("connected missing")
limit = 2**63 - 1
domain = And(connected >= 0, missing > 0, connected <= limit - missing)
claim = And(connected + missing <= limit, connected + missing - connected == missing)
witness = connected + missing == limit
# Relax the guard on connected <= limit - missing.
mutant_domain = And(
    connected >= 0,
    missing > 0,
    Or(connected <= limit - missing, (connected) == (limit - missing) + 1),
)
