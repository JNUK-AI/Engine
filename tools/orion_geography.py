"""Optional offline preparation of north-first, one-metre terrain grids."""

import math
import numpy as np
import rasterio
from rasterio.windows import Window
import shapely as sh
from shapely.ops import substring


def mosaic(paths, *, west, north, width, depth, epsg, nodata=None):
    """Read aligned elevation tiles into a float32 grid in metres.

    West and north locate the outer corner in the projected CRS. Later paths
    replace earlier data on overlaps. Reject misregistration or uncovered cells.
    An explicit datum can replace masked pixels inside tiles, for example tidal
    water in a distant landscape. Uncovered tile gaps still fail.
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
            ).filled(np.nan if nodata is None else nodata)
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


def smooth_profile(stations, heights, curvature):
    """Relax excess second differences on uniform stations without clipping grades."""
    values = heights.astype(float).copy()
    if len(values) < 3:
        return values
    bound = curvature * (stations[1] - stations[0]) ** 2
    for _ in range(32):
        change = np.diff(values, 2)
        excess = change - np.clip(change, -bound, bound)
        if abs(excess).max() < 0.0001:
            break
        values[1:-1] += 0.45 * excess
    return values


def grade_roads(
    ground, ways, blocked, *, road_mask=None, limit=0.30, original=None, sections=None
):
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
    relief = np.zeros_like(ground) if sections is not None else None
    bounds = sh.box(0, 0, *ground.shape[::-1])
    if sections is not None:
        ways = list(ways)
        if len(ways) != len(sections) or any(
            abs(width - s.width) > 0.001 for (_, width), s in zip(ways, sections)
        ):
            raise ValueError("Expected one matching road section per way")
    for index, (source, width) in enumerate(ways):
        policy = sections[index].profile if sections is not None else None
        if not np.isfinite(width) or width <= 0:
            raise ValueError("Road width must be positive and finite")
        radius = width / 2
        # Include the metre samples supporting the outermost road triangles.
        margin = radius + 3
        for line in sh.get_parts(source & bounds):
            if line.length < 1:
                continue
            stations, heights = road_profile(ground, line)
            if policy:
                heights = smooth_profile(stations, heights, policy.curvature)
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
                target = np.interp(along[keep], stations, heights)
                if policy:
                    # Taper the survey allowance away from the centreline so
                    # nearby approaches do not drag a measured climb sideways.
                    allowance = 0.08
                    if not policy.retain_camber:
                        target -= policy.camber * np.minimum(radius, lateral)
                        allowance = 0.10 * np.maximum(0, 1 - lateral / 1.5)
                    relief[cells] = np.maximum(relief[cells], allowance)
                total[cells] += weight * target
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
    # Apply the allowance once after junction blending. A neighbouring
    # verge cannot override a well supported centreline observation.
    allowance = 0.08 if relief is None else relief[active]
    delta -= np.clip(delta, -allowance, allowance)
    ground[active] += influence[active] * confidence * delta

    # Do not grant additional movement to uncertain or separate levels.
    active[active] = confidence == 1
    del weights, influence, relief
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


def knots(edge):
    """Split a rim wherever it crosses a grid edge or terrain diagonal."""
    coords = sh.get_coordinates(edge)
    yield coords[0]
    for p, q in zip(coords, coords[1:]):
        cuts = {1.0}
        for a, b in zip((*p, p[0] - p[1]), (*q, q[0] - q[1])):
            for k in range(math.floor(min(a, b)) + 1, math.ceil(max(a, b))):
                cuts.add((k - a) / (b - a))
        for t in sorted(cuts):
            yield p + t * (q - p)


def terrain_vertices(roof):
    """Vertices of the metre terrain triangles clipped to a simple polygon."""
    points = list(knots(roof.exterior))
    x0, z0, x1, z1 = roof.bounds
    points.extend(
        np.array([x, z])
        for x in range(math.ceil(x0), math.ceil(x1))
        for z in range(math.ceil(z0), math.ceil(z1))
        if roof.contains(sh.Point(x, z))
    )
    return points


def elevation(grid, p):
    """Sample the same diagonal and rounded corners as the rendered terrain."""
    x, z = np.floor(p).astype(int)
    u, v = p - [x, z]
    a, b, c, d = corners(grid, x, z)
    return float(a + (b - a) * u + (d - a) * v + (a + c - b - d) * min(u, v))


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


def grade_vertices(heights, cells, fixed, spacing, limit):
    """Constrain the axial edges of selected road cells in a metric vertex grid.

    The cells mask is one smaller in each axis than the elevation grid. Keep
    protected heights and reject an infeasible proposal before writing back.
    """
    if (
        heights.ndim != 2
        or heights.dtype.kind != "f"
        or cells.shape != tuple(n - 1 for n in heights.shape)
        or fixed.shape != heights.shape
        or fixed.dtype != bool
        or cells.dtype != bool
        or not (spacing > 0 and limit > 0 and np.isfinite(spacing * limit))
    ):
        raise ValueError("Invalid road vertex grid")
    cols = heights.shape[1]
    z, x = np.nonzero(cells)
    base = z * cols + x
    horizontal = np.union1d(base, base + cols)
    vertical = np.union1d(base, base + 1)
    starts = np.r_[horizontal, vertical]
    ends = np.r_[horizontal + 1, vertical + cols]
    ids, edges = np.unique(np.column_stack((starts, ends)), return_inverse=True)
    edges = edges.reshape(-1, 2)
    values = heights.flat[ids].astype(float)
    locked = fixed.flat[ids]
    bounds = np.full(len(edges), spacing * limit)
    project_edges(
        values,
        edges,
        np.where(locked, values, -np.inf),
        np.where(locked, values, np.inf),
        bounds,
        1200,
    )
    if (
        not np.isfinite(values).all()
        or (abs(np.diff(values[edges], axis=1)[:, 0]) > bounds).any()
    ):
        raise ValueError("Incompatible fixed heights on road grid")
    heights.flat[ids] = values


def project_edges(values, edges, lower, upper, bounds, iterations):
    """Share each excess rise between free samples, averaging competing corrections."""
    # Direct vertex pairs use a difference. Metre-centre stencils use
    # the difference between two four-sample corner averages.
    direct = edges.shape[1] == 2
    signs = np.array([1, -1] if direct else [1, 1, -1, -1])
    thresholds = (1 if direct else 4) * np.maximum(0, bounds - 0.008)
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


def edge_stencil(centres, cols):
    """Return compact sample indices and signed edge groups for interior cells."""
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
    return ids, edges


def reconcile_walls(
    ground, survey, mask, fixed, buildings, walls, ways, limit, decks=()
):
    """Refit shared road and wall samples within the mapped width and vertical wall extent."""
    x, z, slopes = road_slopes(ground, mask)
    if not walls or not ways or not (slopes > limit).any():
        return 0
    routes = sh.STRtree([line for line, _ in ways])
    outlines = sh.STRtree([shape for _, shape, _, _ in walls])
    spans = sh.STRtree([sh.LineString(d.points).buffer(d.width / 2 + 2) for d in decks])
    profiles = {}
    targets = {}
    rows, cols = mask.shape
    for k in np.flatnonzero(slopes > limit):
        a, b = x[k], z[k]
        if not (2 <= a < cols - 2 and 2 <= b < rows - 2):
            continue
        point = sh.Point(a + 0.5, b + 0.5)
        if len(spans.query(point, predicate="intersects")):
            continue
        route = routes.nearest(point)
        line, width = ways[route]
        if point.distance(line) > width / 2 or len(
            outlines.query(point, predicate="intersects")
        ):
            continue
        # A road vertex averages adjacent metre samples. Only those supporting
        # the clipped road may move. Keep the core behind each wall fixed.
        zone = np.s_[b - 1 : b + 2, a - 1 : a + 2]
        if not buildings[zone].any():
            continue
        if route not in profiles:
            profiles[route] = road_profile(survey, line)
        stations, heights = profiles[route]
        local = {}
        for j in range(b - 1, b + 2):
            for i in range(a - 1, a + 2):
                if fixed[j, i]:
                    continue
                sample = sh.Point(i + 0.5, j + 0.5)
                h = np.interp(line.project(sample), stations, heights)
                if abs(h - ground[j, i]) > 2.5:
                    continue
                nearby = outlines.query(sample, predicate="dwithin", distance=1)
                if buildings[j, i] and not len(nearby):
                    continue
                if any(
                    shape.boundary.distance(sample) > 1 or not bottom + 0.2 <= h < top
                    for _, shape, bottom, top in (walls[n] for n in nearby)
                ):
                    continue
                ceiling = min((walls[n][3] - 0.5 for n in nearby), default=h)
                local[j, i] = min(h, max(ceiling, ground[j, i]))
        if any(buildings[cell] for cell in local):
            targets.update(local)
    if not targets:
        return 0
    # Include every adjacent road constraint, even for initially safe roads.
    region = np.zeros_like(mask)
    for j, i in targets:
        region[j - 1 : j + 2, i - 1 : i + 2] = True
    selected = region[z, x]
    ids, edges = edge_stencil(z[selected] * cols + x[selected], cols)
    cells = np.divmod(ids, cols)
    initial = ground[cells].copy()
    values = initial.astype(float)
    goal = np.array([targets.get(cell, h) for cell, h in zip(zip(*cells), values)])
    lower, upper = np.minimum(values, goal), np.maximum(values, goal)
    # Aim for a mild edge where the measured profile permits it. Bounds
    # prevent flattening past that profile on a genuine climb. Prioritise
    # the hard limit across all neighbouring edges on the second pass.
    target = np.where(slopes[selected] > limit, min(limit, 0.08), limit)
    project_edges(values, edges, lower, upper, np.tile(target, 4), 100)
    project_edges(values, edges, lower, upper, np.full(len(edges), limit), 200)
    ground[cells] = values
    # Reject patches that transfer a step to another cell after storage.
    while True:
        final = road_slopes(ground, mask)[2]
        bad = final > np.maximum(slopes, limit)
        if not bad.any():
            return int(((slopes > limit) & (final <= limit)).sum())
        region.fill(False)
        for a, b in zip(x[bad], z[bad]):
            region[b - 1 : b + 2, a - 1 : a + 2] = True
        values[region[cells]] = initial[region[cells]]
        ground[cells] = values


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
    ids, edges = edge_stencil(centres, cols)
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
