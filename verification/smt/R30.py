"""Equal and opposite contact impulses conserve pair momentum."""

from z3 import And, Reals

ma, mb, va, vb, impulse = Reals("ma mb va vb impulse")


def conserves(returned):
    return ma * (va - impulse / ma) + mb * (vb + returned / mb) == ma * va + mb * vb


domain = And(ma > 0, mb > 0, va > vb, impulse >= 0)
claim = conserves(impulse)
witness = And(ma != mb, impulse > 0)
mutant = conserves(0)
