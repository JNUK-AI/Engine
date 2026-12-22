"""A simultaneous peak cannot exceed the sum of separate peaks."""

from z3 import And, If, Ints

a,b,c,d = Ints("a b c d")
left = If(a>b,a,b)
right = If(c>d,c,d)
peak = If(a+c>b+d,a+c,b+d)

domain = And(a>=0,b>=0,c>=0,d>=0)
claim = peak <= left + right
witness = peak < left + right
mutant = peak == left + right
