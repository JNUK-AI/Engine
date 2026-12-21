"""A buffered action survives short frames and fires once on the next tick."""

from z3 import And, BitVecs, If, Implies, Int

press, pending = BitVecs("press pending", 7)
ticks = Int("ticks")


def delivery(clear):
    buffered = pending | press
    emitted = If(ticks > 0, buffered, 0)
    next_tick = If(And(clear, ticks > 0), 0, buffered)
    return And(
        (emitted | next_tick) == buffered, (emitted & next_tick) == 0, Implies(ticks == 0, emitted == 0)
    )


domain = And(ticks >= 0, ticks <= 8)
claim = delivery(True)
witness = And(ticks == 0, press != 0)
mutant = delivery(False)
