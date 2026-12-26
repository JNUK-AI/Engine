"""A deficit across the wrap exceeds either isolated endpoint deficit."""

from z3 import And, If, Ints

start, end, refill = Ints("start end refill")
domain = And(start > 0, end > 0, refill >= start + end)
finite = If(start > end, start, end)
claim = And(start + end > finite, start + end <= refill)
witness = start == end
# Relax the guard on start > 0.
mutant_domain = And(start >= 0, end > 0, refill >= start + end)
