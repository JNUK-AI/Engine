"""A pressure exactly on the lower bound is in band."""

from z3 import And, Ints, Or

head,low,high = Ints("head low high")

domain = And(head==low,low>=0,low<high)
claim = And(head>=low,head<=high)
witness = low>0
# Relax the guard on head == low.
mutant_domain = And(Or(head == low, (head) == (low) - 1), low >= 0, low < high)
