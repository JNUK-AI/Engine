"""An ordinary link cannot carry a change of fluid class."""

from z3 import And, Bool, Ints, Not

feed, product = Ints("feed product")
ordinary = Bool("ordinary")

domain = And(ordinary, feed != product)
claim = Not(And(ordinary, feed == product))
witness = feed == 1
# Relax the guard on feed != product.
mutant_domain = ordinary
