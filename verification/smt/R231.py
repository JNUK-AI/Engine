"""Passing evidence from a different candidate cannot authorize release."""

from z3 import And, BoolVal, Bools, Implies

digestMatches, allPresent, allPass = Bools("digestMatches allPresent allPass")
accepted = And(digestMatches, allPresent, allPass)

domain = BoolVal(True)
claim = Implies(accepted, digestMatches)
witness = accepted
mutant = Implies(And(allPresent, allPass), digestMatches)
