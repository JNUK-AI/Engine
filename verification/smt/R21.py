"""A descending payload produces at most one splash across consecutive submerged ticks."""

from z3 import And, If, Reals

previous, current, following = Reals("previous current following")
first = And(previous > 0, current <= 0)


def once(armed):
    second = And(armed, following <= 0)
    return If(first, 1, 0) + If(second, 1, 0) <= 1


domain = And(previous >= current, current >= following)
claim = once(current > 0)
witness = And(previous > 0, current < 0)
mutant = once(previous > 0)
