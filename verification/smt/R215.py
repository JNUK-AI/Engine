"""A rejected installation preserves the installed identity."""

from z3 import And, Bool, If, Ints, Not

installed, staged = Ints("installed staged")
valid = Bool("valid")
result = If(valid, staged, installed)

domain = And(installed != staged, Not(valid))
claim = result == installed
witness = installed > 0
# Relax the guard on Not(valid).
mutant_domain = installed != staged
