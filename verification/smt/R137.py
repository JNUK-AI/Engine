"""An inactive retained cell keeps its opening balance."""

from z3 import And, Ints, Select, Store, Array, IntSort

wet, active, amount, new = Ints("wet active amount new")
field = Array("field", IntSort(), IntSort())
domain = And(wet != active, amount > 0, new >= 0, Select(field, wet) == amount)
claim = Select(Store(field, active, new), wet) == amount
witness = new == 0
mutant = Select(Store(field, wet, new), wet) == amount
