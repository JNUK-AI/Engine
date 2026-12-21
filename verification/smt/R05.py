"""Valid positive and relative OBJ indices resolve inside the vertex array."""

from z3 import And, If, Implies, Ints

index, count = Ints("index count")
offset = If(index > 0, index - 1, count + index)
valid = And(index >= -count, index <= count)
inside = And(offset >= 0, offset < count)

domain = count > 0
claim = Implies(And(valid, index != 0), inside)
witness = index == -count
mutant = Implies(valid, inside)
