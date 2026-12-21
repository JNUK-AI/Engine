"""Two inlets sharing a half-metre square cannot overdraw it and remove four millimetres per litre credited."""

from z3 import And, If, Ints, Real, ToInt, ToReal

depth = Real("depth_mm")
first, second, space = Ints("first_limit second_limit space")
domain = And(depth >= 0, first >= 0, second >= 0, space >= 0)
stock = ToInt(depth * 250000)
budget = If(stock <= space, stock, space)
a = If(first <= budget, first, budget)
b = If(second <= budget - a, second, budget - a)
remaining = depth - ToReal(a + b) * 4 / 1000000
claim = And(remaining >= 0, a + b <= space, remaining * 250000 + a + b == depth * 250000)
witness = And(depth == 4, first == 500000, second == first, space == stock)
mutant = a + If(second <= budget, second, budget) <= stock
