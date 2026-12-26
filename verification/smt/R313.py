"""Moving a grant into transit preserves total stock."""

from z3 import And, Ints

well, main, pumped, released, imported = Ints("well main pumped released imported")
retained = well - pumped + imported
queued = main - released + pumped
domain = And(well >= pumped, pumped >= 0, main >= released, released >= 0, imported >= 0)
claim = retained + queued + released == well + main + imported
witness = And(pumped > 0, And(well == 4, main == 2, pumped == 3, released == 1, imported == 1))
mutant = retained + released == well + main + imported
