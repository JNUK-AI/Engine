"""Reserved and remaining capacity sum to the terminal limit."""

from z3 import And, Ints

capacity, allocated = Ints("capacity allocated")
unused = capacity - allocated

domain = And(capacity >= allocated, allocated >= 0)
claim = And(unused >= 0, unused + allocated == capacity)
witness = capacity > allocated
mutant = unused == capacity
