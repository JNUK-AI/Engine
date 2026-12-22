"""Matching session and tick cannot revive a replaced run."""

from z3 import And, BoolVal, Bools, Implies

runMatches, sessionMatches, tickMatches = Bools("runMatches sessionMatches tickMatches")
accepted = And(runMatches, sessionMatches, tickMatches)

domain = BoolVal(True)
claim = Implies(accepted, runMatches)
witness = accepted
mutant = Implies(And(sessionMatches, tickMatches), runMatches)
