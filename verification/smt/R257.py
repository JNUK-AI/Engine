"""Head below required lift cannot authorise a powered transfer."""

from z3 import And, Ints, Not

head, lift, powered = Ints("head lift powered")

domain = And(head >= 0, lift > head, powered == 1)
claim = Not(And(head >= lift, powered == 1))
witness = head >= 0
# Relax the guard on lift > head.
mutant_domain = And(head >= 0, lift >= head, powered == 1)
