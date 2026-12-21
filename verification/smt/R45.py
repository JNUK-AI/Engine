"""Reversing a directed road swaps turn sense at fixed outgoing direction."""

from z3 import Reals

x, z, u, v = Reals("incoming_x incoming_z outgoing_x outgoing_z")
cross = x * v - z * u


def flips(rx, rz):
    return (rx * v - rz * u > 0) == (cross < 0)


domain = cross != 0
claim = flips(-x, -z)
witness = cross > 0
mutant = flips(-x, z)
