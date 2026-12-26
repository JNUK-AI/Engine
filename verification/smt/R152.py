"""A positive storage change reduces the through-flow needed for continuity."""

from z3 import And, If, Int, Ints, Not, Or

incoming, outgoing, stored = Ints("incoming outgoing stored")

domain = And(stored > 0, outgoing > 0, incoming == outgoing + stored)
claim = incoming - outgoing - stored == 0
witness = stored == 1
# Relax the guard on incoming == outgoing + stored.
mutant_domain = And(
    stored > 0,
    outgoing > 0,
    Or(incoming == outgoing + stored, (incoming) == (outgoing + stored) + 1),
)
