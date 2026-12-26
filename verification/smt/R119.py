"""Crown cover and diameter both reduce the highest permitted invert."""

from z3 import And, Reals

ground, cover, bore = Reals("ground cover bore")
invert = ground - cover - bore
domain = And(cover > 0, bore > 0)
claim = And(ground - (invert + bore) == cover, invert < ground - cover)
witness = ground > cover + bore
# Relax the guard on bore > 0.
mutant_domain = And(cover > 0, bore >= 0)
