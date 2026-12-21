"""Obstruction clipping shortens the camera arm without moving the walker."""

from z3 import And, If, Reals

walker, wanted, hit, margin = Reals("walker wanted hit margin")


def place(clearance):
    arm = If(wanted < hit - clearance, wanted, hit - clearance)
    camera = walker - arm
    return And(camera >= walker - wanted, camera <= walker, camera - margin >= walker - hit)


domain = And(wanted > 0, margin > 0, hit >= margin)
claim = place(margin)
witness = wanted > hit
mutant = place(0)
