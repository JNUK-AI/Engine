"""One braking tick preserves direction or reaches rest for either direction of travel."""

from z3 import Abs, And, If, Implies, Reals

speed, grip = Reals("signed_speed grip")
delta = (1 + 8 * grip) / 60


def brake(clamp):
    reduction = If(speed > delta, delta, If(speed < -delta, -delta, speed))
    next_speed = speed - If(clamp, reduction, If(speed < 0, -delta, delta))
    return And(
        next_speed * speed >= 0,
        Abs(next_speed) <= Abs(speed),
        Implies(Abs(speed) <= delta, next_speed == 0),
    )


domain = And(speed >= -6, speed <= 20, grip >= 0, grip <= 1)
claim = brake(True)
witness = And(speed < 0, speed > -delta)
mutant = brake(False)
