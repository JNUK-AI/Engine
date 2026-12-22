"""A treatment stage needs an explicit recipe."""

from z3 import And, BoolVal, Bools, Implies

recipe, duty, powered, compatible = Bools("recipe duty powered compatible")
accepted = And(recipe, duty, powered, compatible)

domain = BoolVal(True)
claim = Implies(accepted, recipe)
witness = accepted
mutant = Implies(And(duty, powered, compatible), recipe)
