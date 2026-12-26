"""Symmetric roof planes partition the cross-section and meet at the specified ridge height."""

from z3 import And, If, Reals, Xor

left, right, rise, base, x = Reals("left right rise base x")
ridge = (left + right) / 2


def continuous(slope):
    on_left = And(left <= x, x <= ridge)
    on_right = And(ridge < x, x <= right)
    height = base + If(on_left, x - left, right - x) * slope
    return And(
        Xor(on_left, on_right),
        height >= base,
        height <= base + rise,
        base + (ridge - left) * slope == base + rise,
        base + (right - ridge) * slope == base + rise,
    )


domain = And(right > left, rise > 0, x >= left, x <= right)
claim = continuous(2 * rise / (right - left))
witness = And(x == ridge, base > 0)
# Relax the guard on right > left.
mutant_domain = And(right >= left, rise > 0, x >= left, x <= right)
