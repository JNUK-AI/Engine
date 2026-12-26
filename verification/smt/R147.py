"""An internal transfer cancels from a two-store ledger with an import."""

from z3 import And, Ints

a, b, transfer, feed = Ints("a b transfer feed")

domain = And(a >= transfer, transfer >= 0, b >= 0, feed > 0)
claim = a - transfer + b + transfer + feed == a + b + feed
witness = And(transfer > 0, a == transfer)
mutant = a - transfer + b + feed == a + b + feed
