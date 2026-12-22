"""Hiding one pick leaves a distinct pick in the result."""

from z3 import And, If, Int, Ints, Not

hidden, kept = Ints("hidden kept")

domain = And(hidden >= 0, kept > hidden)
claim = If(kept == hidden, -1, kept) == kept
witness = hidden == 1
mutant = hidden == kept
