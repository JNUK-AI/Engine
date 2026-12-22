"""A pressure exactly on the lower bound is in band."""

from z3 import And, Ints

head,low,high = Ints("head low high")

domain = And(head==low,low>=0,low<high)
claim = And(head>=low,head<=high)
witness = low>0
mutant = head>low
