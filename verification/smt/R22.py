"""Crossing a single stride boundary emits one landing and retains the residual phase."""

from z3 import And, If, Reals

phase, distance, stride = Reals("phase distance stride")
total = phase + distance


def landing(crossed):
    remainder = If(crossed, total - stride, total)
    return And(remainder >= 0, remainder < stride, If(crossed, stride, 0) + remainder == total)


domain = And(stride > 0, phase >= 0, phase < stride, distance >= 0, distance <= stride)
claim = landing(total >= stride)
witness = total > stride
mutant = landing(total > stride)
