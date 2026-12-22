"""A fixed joint with unequal invert elevations cannot be continuous."""

from z3 import And, Ints, Not

left, right, joint = Ints("left right joint")

domain = left != right
claim = Not(And(joint == left, joint == right))
witness = joint == left
mutant = joint != left
