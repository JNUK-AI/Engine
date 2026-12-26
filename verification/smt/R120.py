"""An exact positive minimum grade implies downhill flow."""

from z3 import And, Reals

length, grade, start = Reals("length grade start")

domain = And(length > 0, grade > 0)
claim = start - length * grade < start
witness = length == 1
# Relax the guard on length > 0.
mutant_domain = And(length >= 0, grade > 0)
