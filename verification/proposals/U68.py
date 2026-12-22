"""An excluded ancestor prevents sharing its dependent product."""

from z3 import And, BoolVal, Bools, Implies

localAllowed, parentsAllowed, termsKnown = Bools("localAllowed parentsAllowed termsKnown")
accepted = And(localAllowed, parentsAllowed, termsKnown)

domain = BoolVal(True)
claim = Implies(accepted, parentsAllowed)
witness = accepted
mutant = Implies(And(localAllowed, termsKnown), parentsAllowed)
