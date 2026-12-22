"""Classified and outstanding keys partition a bounded request count."""

from z3 import And, Ints

requested, classified = Ints("requested classified")
unresolved = requested - classified

domain = And(requested >= classified, classified >= 0)
claim = And(unresolved >= 0, unresolved + classified == requested)
witness = requested > classified
mutant = unresolved == requested
