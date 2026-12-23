"""A worse fitting error cannot win by improving validation alone."""

from z3 import And, If, Ints

best, worse, validation, holdout = Ints("best worse validation holdout")
domain = And(best >= 0, worse > best, validation > holdout, holdout >= 0)
selection = If(worse < best, 1, 0)
claim = selection == 0
witness = And(worse == best + 1, validation == holdout + 2)
mutant = If(worse + holdout < best + validation, 1, 0) == selection
