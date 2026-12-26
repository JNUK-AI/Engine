"""A cross-class flow without a declared converter is barred."""

from z3 import And, Bools, Not, Or

same, compatible, converter = Bools("same compatible converter")
domain = And(Not(same), compatible, Not(converter))
claim = Not(Or(same, And(converter, compatible)))
witness = compatible
# Relax the guard on Not(same).
mutant_domain = And(compatible, Not(converter))
