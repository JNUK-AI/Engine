"""Capped impact wear stays bounded and cannot increase available drive."""

from z3 import And, If, Reals

wear, energy, threshold, drive = Reals("wear energy threshold drive")
raw = wear + If(energy > threshold, energy - threshold, 0)


def bounded(cap):
    after = If(raw > cap, cap, raw)
    return And(after >= 0, after <= 1, drive * (1 - after) <= drive * (1 - wear))


domain = And(wear >= 0, wear <= 1, energy >= 0, threshold > 0, drive > 0)
claim = bounded(1)
witness = raw > 1
mutant = bounded(2)
