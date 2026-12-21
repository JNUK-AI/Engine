"""Reversing the source direction exchanges priority sides and preserves unknown priority."""

from z3 import And, If, Int

priority = Int("priority")


def reverse(p):
    return If(p == 0, 0, 3 - p)


def consistent(back):
    return And(reverse(back) == priority, (back == priority) == (priority == 0))


domain = And(priority >= 0, priority <= 2)
claim = consistent(reverse(priority))
witness = priority == 2
mutant = consistent(3 - priority)
