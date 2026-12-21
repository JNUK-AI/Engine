"""A directed lane handoff cannot cross a disconnected or vertically separated endpoint."""

from z3 import And, Bools, Implies, Ints

a, b, level_a, level_b = Ints("end_node start_node level_a level_b")
outgoing, allowed = Bools("outgoing allowed")


def connects(shared):
    join = And(shared, outgoing, allowed)
    return Implies(join, And(a == b, level_a == level_b))


domain = And(a > 0, b > 0)
claim = connects(And(a == b, level_a == level_b))
witness = And(a == b, level_a == level_b, outgoing, allowed)
mutant = connects(a == b)
