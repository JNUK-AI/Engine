"""Two distinct owners cannot both be the sole owner of one store."""

from z3 import And, Ints

owners, = Ints("owners")

domain = And(owners >= 2, owners <= 4)
claim = owners != 1
witness = owners >= 0
mutant = owners == 1
