"""Recovery after the inclusive deadline misses the target."""

from z3 import And, Ints

deadline, restored, delay = Ints("deadline restored delay")
domain = And(deadline > 0, delay > 0, restored == deadline + delay)
claim = restored > deadline
witness = delay == 1
mutant = restored > deadline + 1
