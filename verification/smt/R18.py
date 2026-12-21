"""Focus loss clears captured mouse movement before recapture."""

from z3 import And, Bools, If, Implies, Or, Reals

pending, motion = Reals("pending motion")
playing, request = Bools("playing request")


def recapture(discard):
    # Lose focus for one frame, then resume capture before the next motion.
    residual = If(discard, 0, pending)
    delta = If(And(playing, request), residual + motion, 0)
    return Implies(And(playing, request), delta == motion)


domain = Or(playing, request)
claim = recapture(True)
witness = And(playing, request, pending != 0)
mutant = recapture(False)
