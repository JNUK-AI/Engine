"""Equal vertical offsets on camera eye and target preserve the view vector."""

from z3 import Reals

eye, target, lift = Reals("eye target lift")


def relative(target_lift):
    return target + target_lift - (eye + lift) == target - eye


domain = eye != target
claim = relative(lift)
witness = lift > 0
mutant = relative(0)
