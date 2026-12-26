"""Two distinct owners cannot both be the sole owner of one store."""

from z3 import And, Ints

owners, = Ints("owners")

domain = And(owners >= 2, owners <= 4)
claim = owners != 1
witness = owners >= 0
# Relax the guard on owners >= 2.
mutant_domain = owners <= 4
