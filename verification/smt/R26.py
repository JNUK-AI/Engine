"""Projection of incoming velocity onto a unit wall tangent preserves tangential motion."""

from z3 import And, Reals

vx, vz, nx, nz = Reals("vx vz nx nz")
normal = vx * nx + vz * nz


def slide(scale):
    x, z = vx - scale * normal * nx, vz - scale * normal * nz
    return And(x * nx + z * nz == 0, x * nz - z * nx == vx * nz - vz * nx)


domain = And(nx * nx + nz * nz == 1, normal < 0)
claim = slide(1)
witness = And(nx == 1, vz != 0)
# Relax the guard on nx * nx + nz * nz == 1.
mutant_domain = normal < 0
