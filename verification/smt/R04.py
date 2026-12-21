"""At 60 Hz the accumulator emits at most eight ticks and retains a sub-tick remainder with rounding tolerance."""

from z3 import Abs, And, If, Q, Reals, ToInt

elapsed, carry = Reals("seconds carry")
ready = carry + If(60 * elapsed < 8, 60 * elapsed, 8)
epsilon = Q(1, 10**12)
whole = ToInt(ready + epsilon)


def step(cap):
    ticks = If(whole < cap, whole, cap)
    remainder = If(ready < ticks, 0, ready - ticks)
    return And(ticks >= 0, ticks <= 8, remainder < 1, Abs(ticks + remainder - ready) <= epsilon)


domain = And(elapsed > 0, carry >= 0, carry < 1)
claim = step(8)
witness = And(elapsed > 1, carry > 0)
mutant = step(9)
