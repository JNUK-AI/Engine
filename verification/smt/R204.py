"""Any missing treatment interlock prevents processing."""

from z3 import And, Bools, Implies, Not, Or

recipe, manual, duty, power = Bools("recipe manual duty power")
active = And(recipe, manual, duty, power)

domain = Or(recipe, manual)
claim = Implies(Or(Not(manual), Not(duty), Not(power)), Not(active))
witness = active
mutant = Implies(And(recipe, manual, duty), active)
