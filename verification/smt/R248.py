"""An inadequate observed bore cannot pass the peak rating check."""

from z3 import And, Ints, Not

rating, peak = Ints("rating peak")

domain = And(rating >= 0, peak > rating)
claim = peak - rating > 0
witness = rating >= 0
# Relax the guard on peak > rating.
mutant_domain = And(rating >= 0, peak >= rating)
