"""A reachable fallback receives a request too large for the preferred sink."""

from z3 import And, If, Ints

demand, near, far = Ints("demand near far")
domain = And(near >= 0, near < demand, demand <= far)
assigned = If(near >= demand, 0, If(far >= demand, demand, 0))
claim = And(assigned == demand, far - assigned >= 0)
witness = far == demand
# Relax the guard on near < demand.
mutant_domain = And(near >= 0, near <= demand, demand <= far)
