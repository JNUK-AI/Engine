"""A paused cursor preserves its fractional remainder."""

from z3 import And, Ints

carry, divisor = Ints("carry divisor")

domain = And(carry > 0, divisor > carry)
claim = carry % divisor == carry
witness = carry >= 0
mutant = carry % divisor == 0
