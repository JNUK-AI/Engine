"""A return to the surface cancels the corresponding storage debit."""

from z3 import And, Ints

store, cell, volume = Ints("store cell volume")

domain = And(volume >= 0, store >= volume, cell >= 0)
claim = store - volume + cell + volume == store + cell
witness = And(volume > 0, store == volume)
mutant = store - volume + cell == store + cell
