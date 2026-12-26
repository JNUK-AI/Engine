"""Each signed exponent survives a seven-axis projection and replacement of its own coordinate."""

from z3 import Abs, And, Ints, Select, Store, Array, IntSort

axis, power = Ints("axis power")
base = Array("base", IntSort(), IntSort())
domain = And(axis >= 0, axis < 7, power >= -32, power <= 32)
claim = Select(Store(base, axis, power), axis) == power
witness = And(power == -2, axis == 2)
mutant = Select(Store(base, axis, power), axis) == Abs(power)
