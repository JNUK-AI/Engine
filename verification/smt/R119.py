"""Crown cover and diameter both reduce the highest permitted invert."""

from z3 import And, Reals

ground, cover, bore = Reals("ground cover bore")
invert = ground - cover - bore
domain = And(cover > 0, bore > 0)
claim = And(ground - (invert + bore) == cover, invert < ground - cover)
witness = ground > cover + bore
mutant = ground - ((ground - cover) + bore) == cover
