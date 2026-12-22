"""A coincident original observation cannot receive a generated reading."""

from z3 import And, Bools, Not

original, same_field, coincident, live = Bools("original same_field coincident live")
reading = And(Not(original), same_field, coincident, live)

domain = And(original, same_field, coincident)
claim = Not(reading)
witness = live
mutant = Not(And(same_field, coincident, live))
