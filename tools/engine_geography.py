"""Optional offline preparation of north-first, one-metre terrain grids."""

import numpy as np
import rasterio
from rasterio.windows import Window
import shapely as sh
from shapely.ops import substring


def mosaic(paths, *, west, north, width, depth, epsg):
    """Read aligned elevation tiles into a float32 grid in metres.

    West and north locate the outer corner in the projected CRS. Later paths
    replace earlier data on overlaps. Reject misregistration or uncovered cells.
    """
    grid = np.full((depth, width), np.nan, np.float32)
    for path in paths:
        with rasterio.open(path) as src:
            transform = src.transform
            x, z = transform.c - west, north - transform.f
            if (
                src.crs is None
                or src.crs.to_epsg() != epsg
                or (transform.a, transform.b, transform.d, transform.e) != (1, 0, 0, -1)
                or not x.is_integer()
                or not z.is_integer()
            ):
                raise ValueError(f"Incompatible metre grid in {path}")
            x, z = int(x), int(z)
            left, top = max(0, x), max(0, z)
            right, bottom = min(width, x + src.width), min(depth, z + src.height)
            if left >= right or top >= bottom:
                continue
            window = Window(left - x, top - z, right - left, bottom - top)
            grid[top:bottom, left:right] = src.read(
                1, window=window, masked=True, out_dtype="float32"
            ).filled(np.nan)
    if not np.isfinite(grid).all():
        raise ValueError("Incomplete terrain coverage")
    return grid


def road_profile(ground, line):
    """Bilinearly sample metre centres and reject short anomalies on a slope."""
    stations = np.linspace(0, line.length, int(np.ceil(line.length)) + 1)
    points = sh.get_coordinates(sh.line_interpolate_point(line, stations))
    x, z = np.clip(points - 0.5, 0, np.array(ground.shape[::-1]) - 1).T
    a, b = x.astype(int), z.astype(int)
    c, d = np.ceil(x).astype(int), np.ceil(z).astype(int)
    u, v = x - a, z - b
    heights = (1 - v) * ((1 - u) * ground[b, a] + u * ground[b, c]) + v * (
        (1 - u) * ground[d, a] + u * ground[d, c]
    )
    # Each symmetric pair predicts the same centre on a constant incline.
    estimates = np.full((9, len(stations)), np.nan)
    estimates[0] = heights
    for step in range(1, 9):
        estimates[step, step:-step] = (heights[: -2 * step] + heights[2 * step :]) / 2
    return stations, np.nanmedian(estimates, axis=0)


def grade_roads(ground, ways, blocked, *, road_mask=None, limit=0.30, original=None):
    """Constrain crossfall in a floating-point elevation grid in place.

    Supply (Shapely linestring, width in metres) pairs in local east/south
    coordinates and a matching boolean mask of cells to preserve. Blend
    overlapping profiles before applying any changes to the original grid.
    Check the stored centimetre surface against the survey and metre edge
    limit. Supply a boolean mask for clipped roads, otherwise use the line
    buffers. Blocked cells remain fixed even when inside a road. Return
    column indices, row indices, survey slopes and initial fit slopes in
    mask order so the auditor can compare both stages with the final grid.
    If bridge joins were restored, supply the independent pre-repair grid
    as original so that the same safety check covers both corrections.
    """
    if ground.ndim != 2 or ground.dtype.kind != "f":
        raise ValueError("Expected a floating-point terrain grid")
    if blocked.shape != ground.shape or blocked.dtype != np.bool_:
        raise ValueError("Expected a matching boolean protection mask")
    if limit <= 0 or not np.isfinite(limit):
        raise ValueError("Expected a positive finite slope limit")
    if road_mask is not None and (
        road_mask.shape != ground.shape or road_mask.dtype != np.bool_
    ):
        raise ValueError("Expected a matching boolean carriageway mask")
    if original is not None and (
        original.shape != ground.shape or np.shares_memory(original, ground)
    ):
        raise ValueError("Expected a separate matching pre-repair grid")
    infer = road_mask is None
    if infer:
        road_mask = np.zeros_like(blocked)
    total = np.zeros_like(ground)
    weights = np.zeros_like(ground)
    influence = np.zeros_like(ground)
    bounds = sh.box(0, 0, *ground.shape[::-1])
    for source, width in ways:
        if not np.isfinite(width) or width <= 0:
            raise ValueError("Road width must be positive and finite")
        radius = width / 2
        # Include the metre samples supporting the outermost road triangles.
        margin = radius + 3
        for line in sh.get_parts(source & bounds):
            if line.length < 1:
                continue
            stations, heights = road_profile(ground, line)
            # Bound temporary rasters even on long diagonal ways.
            for start in np.arange(0, line.length, 100):
                end = min(start + 100, line.length)
                left, top, right, bottom = substring(line, start, end).bounds
                z, x = np.mgrid[
                    max(0, int(top - margin)) : min(
                        ground.shape[0], int(bottom + margin + 1)
                    ),
                    max(0, int(left - margin)) : min(
                        ground.shape[1], int(right + margin + 1)
                    ),
                ]
                points = sh.points(x + 0.5, z + 0.5)
                distance = sh.distance(line, points)
                if infer:
                    road_mask[z, x] |= distance <= radius
                valid = (distance < margin) & ~blocked[z, x]
                along = sh.line_locate_point(line, points[valid])
                keep = (along >= start) & ((along < end) | (end == line.length))
                cells = z[valid][keep], x[valid][keep]
                lateral = distance[valid][keep]
                fade = np.minimum(1, (margin - lateral) / 1.5)
                weight = fade / (1 + (lateral / radius) ** 2)
                total[cells] += weight * np.interp(along[keep], stations, heights)
                weights[cells] += weight
                influence[cells] = np.maximum(influence[cells], fade)

    active = weights > 0
    # Reuse the accumulator for the blended centreline profile.
    total[active] /= weights[active]
    total[~active] = np.nan
    delta = total[active] - ground[active]
    # Leave ordinary camber intact, retaining at most 8 cm of a large outlier.
    # A cliff or separate level is poor evidence for reshaping terrain.
    confidence = np.clip((5 - np.abs(delta)) / 1.5, 0, 1)
    if original is None:
        original = ground.copy()
    ground[active] += (
        influence[active] * confidence * (delta - np.clip(delta, -0.08, 0.08))
    )

    # Do not grant additional movement to uncertain or separate levels.
    active[active] = confidence == 1
    del weights, influence
    return constrain_edges(ground, original, road_mask, active, limit, total)


def corners(ground, x, z):
    """Return NW, NE, SE, SW terrain corner heights using runtime edge clamping."""

    def corner(i, j):
        i = i.clip(1, ground.shape[1] - 1)
        j = j.clip(1, ground.shape[0] - 1)
        return (
            sum(np.rint(ground[j - dz, i - dx] * 100) for dx in (0, 1) for dz in (0, 1))
            / 400
        )

    return corner(x, z), corner(x + 1, z), corner(x + 1, z + 1), corner(x, z + 1)


def road_slopes(ground, mask):
    """Measure the steepest metre edge per road cell using rounded terrain corners."""
    z, x = np.nonzero(mask)
    a, b, c, d = corners(ground, x, z)
    slopes = np.maximum.reduce([abs(a - b), abs(b - c), abs(c - d), abs(d - a)])
    # Integer centimetres averaged over four samples give 2.5 mm increments.
    return x, z, np.rint(slopes * 400) / 400


def steady_slope(original, x, z):
    """Identify sustained inclines by consistency of metre rises over an eight-metre run."""
    steady = np.zeros(len(x), bool)
    for grid, along, across in ((original, x, z), (original.T, z, x)):
        start = np.clip(along - 4, 0, max(0, grid.shape[1] - 9))
        end = np.minimum(start + 8, grid.shape[1] - 1)
        rise = (grid[across, end] - grid[across, start]) / (end - start)
        consistent = abs(rise) > 0.15
        for offset in range(min(8, grid.shape[1] - 1)):
            i = start + offset
            consistent &= abs(grid[across, i + 1] - grid[across, i] - rise) < 0.05
        steady |= consistent
    return steady


def project_edges(values, edges, lower, upper, bounds, iterations):
    """Share each excess rise between free samples, averaging competing corrections."""
    signs = np.array([1, 1, -1, -1])
    # Allow for centimetre rounding at both ends of the edge.
    thresholds = 4 * np.maximum(0, bounds - 0.008)
    for _ in range(iterations):
        diff = values[edges] @ signs
        excess = abs(diff) - thresholds
        active = excess > 0.001
        if not active.any():
            break
        affected = edges[active]
        direction = -np.sign(diff[active])[:, None] * signs
        movable = np.where(
            direction > 0,
            values[affected] < upper[affected],
            values[affected] > lower[affected],
        )
        share = excess[active] / movable.sum(axis=1).clip(1)
        change = direction * movable * share[:, None]
        step = np.bincount(
            affected.ravel(), weights=change.ravel(), minlength=len(values)
        )
        count = np.bincount(affected[movable], minlength=len(values))
        # Damping prevents neighbouring edges from exchanging the same error.
        values[:] = np.clip(values + 0.65 * step / count.clip(1), lower, upper)


def supported_banks(original, profile, mask, cells):
    """Find bank returns continuing off the road beside a supported profile."""
    z, x = cells
    residual = original[cells] - profile[cells]
    # Only reconsider large discrepancies on the narrow strip of samples
    # feeding the road triangles. NaNs mark protected or ungraded terrain.
    candidates = np.flatnonzero((abs(residual) > 3.5) & (abs(residual) < 12))
    result = np.zeros(len(x), bool)
    if not len(candidates):
        return result
    a, b = z[candidates], x[candidates]
    reference = profile[a, b]
    direction = np.sign(residual[candidates])
    support = np.zeros(len(a), int)
    outside = np.zeros(len(a), int)
    for dz in range(-5, 6):
        for dx in range(-5, 6):
            if dx * dx + dz * dz > 25 or (dx == 0 and dz == 0):
                continue
            i, j = a + dz, b + dx
            valid = (i >= 0) & (i < mask.shape[0]) & (j >= 0) & (j < mask.shape[1])
            i, j = i[valid], j[valid]
            target = profile[i, j]
            support[valid] += (
                mask[i, j]
                & (abs(original[i, j] - target) < 0.35)
                & (abs(target - reference[valid]) < 0.60)
            )
            if max(abs(dx), abs(dz)) <= 2:
                outside[valid] += ~mask[i, j] & (
                    direction[valid] * (original[i, j] - reference[valid]) > 3.5
                )
    result[candidates] = (outside >= 2) & (support >= 5)
    return result


def constrain_edges(ground, original, mask, adjustable, limit, profile):
    """Refine only around residual steep road cells, then check the stored surface."""
    x, z, before = road_slopes(original, mask)
    _, _, after = road_slopes(ground, mask)
    steep = after > limit
    if not steep.any():
        return x, z, before, after
    rows, cols = mask.shape
    area = np.zeros_like(mask)
    for dz in range(-3, 4):
        for dx in range(-3, 4):
            area[
                (z[steep] + dz).clip(0, rows - 1), (x[steep] + dx).clip(0, cols - 1)
            ] = True
    # Repeated corners on the survey perimeter are handled by the final check.
    area[[0, -1], :] = False
    area[:, [0, -1]] = False
    local = area[z, x]
    centres = z[local] * cols + x[local]
    # Shared samples cancel. Four signed heights remain per metre edge:
    # east minus west or south minus north, divided by four.
    offsets = (
        [1, 1 - cols, -1, -1 - cols],
        [1, 1 + cols, -1, -1 + cols],
        [cols, cols - 1, -cols, -cols - 1],
        [cols, cols + 1, -cols, -cols + 1],
    )
    stencil = np.vstack([centres[:, None] + offset for offset in offsets])
    ids, edges = np.unique(stencil, return_inverse=True)
    edges = edges.reshape(-1, 4)
    cells = np.divmod(ids, cols)
    surveyed = original[cells]
    proposal = ground[cells]
    # Preserve a consistent run supported by both survey and centreline.
    stable = steady_slope(original, cells[1], cells[0]) & (
        abs(surveyed - proposal) < 0.1
    )
    banks = supported_banks(original, profile, mask, cells) & ~stable
    proposal[banks] = profile[cells][banks]
    proposal[stable] = surveyed[stable]
    # Allow a partial or full reversal, with at most 40 cm of extra travel
    # on reliable samples. Fixed samples have identical lower and upper bounds.
    slack = 0.4 * (adjustable[cells] & ~stable)
    lower = np.minimum(surveyed, proposal) - slack
    upper = np.maximum(surveyed, proposal) + slack
    values = proposal.astype(float)

    # Try to repair moderate outliers first. For large discontinuities do
    # not target a normal road slope unless one surface already supports it.
    raw = np.tile(before[local], 4)
    fitted = np.tile(after[local], 4)
    safe = (raw <= limit) | (fitted <= limit)
    original_bound = np.where(safe, limit, raw)
    target = np.where(np.minimum(raw, fitted) > 0.8, original_bound, limit)
    # Narrow junctions can need several passes along shared edges.
    project_edges(values, edges, lower, upper, target, 200)
    # Where fixed banks conflict, prioritise keeping previously usable
    # edges and avoid making the initial profile's remaining cliffs worse.
    project_edges(values, edges, lower, upper, original_bound, 60)
    project_edges(values, edges, lower, upper, np.where(safe, limit, fitted), 50)
    ground[cells] = values

    # A bounded fit can be infeasible. Restore all nine supporting samples
    # of each newly steep cell, including neighbours affected by rollback.
    # Each pass permanently restores at least one changed sample.
    while True:
        _, _, final = road_slopes(ground, mask)
        bad = (final > limit) & (before <= limit)
        if not bad.any():
            break
        for dz in (-1, 0, 1):
            for dx in (-1, 0, 1):
                support = (z[bad] + dz).clip(0, rows - 1), (x[bad] + dx).clip(
                    0, cols - 1
                )
                ground[support] = original[support]
    return x, z, before, after
