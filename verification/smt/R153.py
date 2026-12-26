"""An excessive residual bars commit and unchanged effective heads repeat the same deterministic residual."""

from z3 import And, Function, RealSort, Reals

# Hold opening inventories and controls fixed. A scalar head represents the full trial key.
head, proposed, tolerance = Reals("head proposed tolerance")
residual = Function("residual", RealSort(), RealSort())
domain = And(tolerance >= 0, residual(head) > tolerance, proposed == head)
claim = And(residual(proposed) > tolerance, residual(proposed) == residual(head))
witness = tolerance > 0
# Relax the guard on residual(head) > tolerance.
mutant_domain = And(tolerance >= 0, residual(head) >= tolerance, proposed == head)
