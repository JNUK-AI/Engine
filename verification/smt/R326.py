"""An invalid humidity or unit leaves the selected profile identifier unchanged."""

from z3 import And, Bool, If, Ints, Not

prior, request, humidity = Ints("prior request humidity")
unit = Bool("unit")
valid = And(unit, humidity >= 0, humidity <= 100)
domain = And(prior >= 0, request >= 0, Not(valid))
claim = If(valid, request, prior) == prior
witness = And(unit, humidity == 101, request != prior)
mutant = If(unit, request, prior) == prior
