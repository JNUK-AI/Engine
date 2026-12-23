"""Only a successful unpaused poll publishes pending work and restart clears one session in isolation."""

from z3 import And, Array, Bools, If, Implies, IntSort, Ints, Not, Or, Store

clocks = Array("clocks", IntSort(), IntSort())
owner, peer = Ints("owner peer")
tick, other = clocks[owner], clocks[peer]
pending, paused, ready, wait, success, restart = Bools("pending paused ready wait success restart")
domain = And(owner != peer, tick >= 0, other > 0)
consume = And(pending, Not(paused), Or(ready, wait))
publish = And(consume, success)
closing = If(restart, 0, tick + If(publish, 1, 0))
retained = And(Not(restart), pending, Not(consume))
updated = Store(clocks, owner, closing)
claim = And(
    updated[peer] == other,
    Implies(restart, And(updated[owner] == 0, Not(retained))),
    Implies(And(paused, Not(restart)), And(closing == tick, retained == pending)),
    Implies(closing > tick, And(pending, success, Not(paused), Not(retained))),
    Implies(And(publish, Not(restart)), closing == tick + 1),
    Implies(And(consume, Not(success), Not(restart)), And(closing == tick, Not(retained))),
)
witness = And(pending, wait, Not(ready), Not(paused), success, Not(restart))
mutant = If(restart, 0, tick + If(consume, 1, 0)) == closing
