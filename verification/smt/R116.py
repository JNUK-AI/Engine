"""An installed directed booster excludes reverse traversal while disabled."""

from z3 import And, Bools, Not, Or

installed, enabled, reverse = Bools("installed enabled reverse")
domain = And(installed, Not(enabled), reverse)
claim = Not(And(reverse, Not(installed)))
witness = reverse
mutant = Not(And(reverse, Or(Not(installed), Not(enabled))))
