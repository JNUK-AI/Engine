"""Downward Earth acceleration reduces vertical speed by 981 centimetres per second in one second."""

from z3 import And, Reals

velocity, gravity, duration = Reals("velocity gravity duration")
domain = And(gravity == -981, duration == 1)
claim = velocity + gravity * duration == velocity - 981
witness = velocity == 0
mutant_domain = And(gravity <= 0, duration == 1)
