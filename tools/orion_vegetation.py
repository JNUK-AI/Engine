"""Sample vegetation in local east/south metres using project eligibility rules."""

import numpy as np
import shapely as sh


def woodland_crowns(surface, ground, woodland):
    """Yield the strongest return above four metres per interior eight-metre patch."""
    if (
        ground.shape != surface.shape
        or woodland.shape != ground.shape
        or woodland.dtype != np.bool_
    ):
        raise ValueError("Expected aligned elevations and a boolean woodland mask")
    depth, width = ground.shape
    for z in range(4, depth - 4, 8):
        for x in range(4, width - 4, 8):
            patch = (
                surface[z - 4 : z + 4, x - 4 : x + 4]
                - ground[z - 4 : z + 4, x - 4 : x + 4]
            )
            dz, dx = np.unravel_index(patch.argmax(), patch.shape)
            a, b = x + dx - 4, z + dz - 4
            if patch[dz, dx] > 4 and woodland[b, a]:
                yield a, b


def hedge_points(line, excluded, eligible, *, spacing):
    """Sample a hedge against metre exclusions and half-metre land eligibility."""
    if not np.isfinite(spacing) or spacing <= 0:
        raise ValueError("Hedge spacing must be positive and finite")
    depth, width = excluded.shape
    if (
        eligible.shape != (depth * 2, width * 2)
        or eligible.dtype != np.bool_
        or excluded.dtype != np.bool_
    ):
        raise ValueError("Expected metre exclusions and half-metre eligibility masks")
    for point in sh.line_interpolate_point(line, np.arange(0, line.length, spacing)):
        x, z = round(point.x, 3), round(point.y, 3)
        if not (1 <= x < width - 1 and 1 <= z < depth - 1):
            continue
        if excluded[int(z), int(x)]:
            continue
        row, col = int(2 * z), int(2 * x)
        if eligible[row - 1 : row + 2, col - 1 : col + 2].all():
            yield x, z


def canopy_height(surface, ground):
    """Subtract aligned metre grids in floating point to preserve signed differences."""
    if surface.shape != ground.shape or ground.ndim != 2:
        raise ValueError("Expected matching metre grids")
    return np.subtract(
        surface, ground, dtype=np.result_type(surface, ground, np.float32)
    )


def additional_crowns(surface, ground, existing, allowed, evidence_at):
    """Yield spaced metre peaks in descending height order.

    Both callbacks receive arrays of local column and row indices and return
    boolean arrays. Evaluate expensive evidence only for viable canopy peaks.
    Pad partial five-metre blocks outside the grid with negative infinity.
    """
    height = canopy_height(surface, ground)
    depth, width = height.shape
    padded = height
    if depth % 5 or width % 5:
        padded = np.pad(
            height, ((0, -depth % 5), (0, -width % 5)), constant_values=-np.inf
        )
    columns = padded.shape[1] // 5
    blocks = padded.reshape(-1, 5, columns, 5).transpose(0, 2, 1, 3).reshape(-1, 25)
    tops = blocks.max(axis=1)
    ids = np.flatnonzero((tops >= 4) & (tops < 34))
    offsets = blocks[ids].argmax(axis=1)
    z = ids // columns * 5 + offsets // 5
    x = ids % columns * 5 + offsets % 5
    yield from supported_crowns(height, existing, allowed, evidence_at, (x, z))


def supported_crowns(height, existing, allowed, evidence_at, stations):
    """Filter (X, Z) index arrays against canopy height in metres and prior stems."""
    x, z = stations
    if height.ndim != 2 or x.shape != z.shape:
        raise ValueError("Expected paired coordinates and a metre grid")
    depth, width = height.shape
    interior = (z > 3) & (z < depth - 4) & (x > 3) & (x < width - 4)
    x, z = x[interior], z[interior]
    if not len(x):
        return
    eligible = allowed(x, z).copy()
    eligible &= (height[z, x] >= 4) & (height[z, x] < 34)
    # Reject isolated spikes and narrow poles.
    eligible &= (
        sum(height[z + j, x + i] > 3 for j in (-1, 0, 1) for i in (-1, 0, 1)) >= 5
    )
    x, z = x[eligible], z[eligible]
    evidence = evidence_at(x, z)
    occupied = np.zeros((depth + 14, width + 14), bool)
    dz, dx = np.ogrid[-7:8, -7:8]
    disc = dz * dz + dx * dx < 49

    def reserve(a, b):
        occupied[b : b + 15, a : a + 15] |= disc

    for a, b in existing:
        reserve(a, b)
    for k in np.argsort(-height[z, x], kind="stable"):
        a, b = x[k], z[k]
        if evidence[k] and not occupied[b + 7, a + 7]:
            reserve(a, b)
            yield a, b
