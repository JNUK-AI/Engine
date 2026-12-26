"""A scheduled permission cannot override a failed device."""

from z3 import And, Bools, Not

scheduled, failed = Bools("scheduled failed")

domain = And(scheduled, failed)
claim = Not(And(scheduled, Not(failed)))
witness = failed
# Relax the guard on failed.
mutant_domain = scheduled
