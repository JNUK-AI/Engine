"""An estimated grandparent remains visible through a derived parent."""

from z3 import And, Bools, Not, Or

ancestor, parent = Bools("ancestor parent")

domain = And(ancestor, Not(parent))
claim = Or(ancestor, parent)
witness = ancestor
mutant = parent
