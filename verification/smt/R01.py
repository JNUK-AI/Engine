"""Strictly decreasing parent ranks prevent a cycle after reparenting."""

from z3 import And, Bool, Implies, Ints, Not

child, parent, ancestor = Ints("child parent ancestor")
# Any pre-existing nonempty path from parent to child would strictly decrease rank.
path = Bool("parent_reaches_child")
ranks = Implies(path, parent > child)

domain = And(child >= 0, parent >= 0, ancestor >= 0, ranks, ancestor <= parent)
claim = Implies(parent < child, And(Not(path), ancestor < child))
witness = And(parent < child, ancestor < parent)
mutant = Implies(parent != child, And(Not(path), ancestor < child))
