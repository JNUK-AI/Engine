"""Vertex curvature grading, bank support, wall reconciliation and edge constraints."""


import math
from typing import NamedTuple
import numpy as np
import rasterio
from rasterio.windows import Window
import shapely as sh
from shapely.ops import substring
from orion_geography import (
    VertexConstraints,
    _grid_triangles,
    corners,
    road_profile,
    road_slopes,
    steady_slope,
)


def _section_weights(vertices, shape, sections, spacing, crossfall):
    """Reduce lateral tilt using the same NW–SE triangles as Terrain.height."""
    locked, ids = vertices
    points = np.asarray(sections, dtype=float) / spacing
    if (
        not np.isfinite(crossfall)
        or crossfall < 0
        or points.ndim != 3
        or points.shape[1:] != (2, 2)
    ):
        raise ValueError("Invalid road cross sections")
    corners, weights = _grid_triangles(points, shape)
    if not len(ids):
        return None
    limit = np.linalg.norm(points[:, 1] - points[:, 0], axis=1) * spacing * crossfall
    weights[:, 0] *= -1
    # Skip clipped sections where an endpoint needs unsupported terrain.
    index = np.minimum(np.searchsorted(ids, corners), len(ids) - 1)
    use = ((ids[index] == corners) | (weights == 0)).all(axis=(1, 2))
    index = index[use].reshape(-1, 6)
    weights = weights[use].reshape(-1, 6)
    limit = limit[use]
    mass = np.bincount(index.ravel(), weights=abs(weights).ravel(), minlength=len(ids))
    free = (mass > 0) & ~locked
    return index, weights, limit, mass, free


def _relax_sections(values, constraints, iterations):
    """Distribute each excess rise to free corners according to their influence."""
    index, weights, limit, mass, free = constraints
    for _ in range(iterations):
        rise = (values[index] * weights).sum(axis=1)
        excess = rise - np.clip(rise, -limit, limit)
        active = abs(excess) > 0.001
        if not active.any():
            break
        change = weights[active] * excess[active, None]
        total = np.bincount(
            index[active].ravel(), weights=change.ravel(), minlength=len(values)
        )
        values[free] -= 0.7 * total[free] / mass[free]


def _check_vertices(heights, cells, fixed, spacing, limit):
    """Require float heights and matching cell and vertex masks."""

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


def _vertex_bounds(vertices, values, heights, spacing, constraints):
    """Check optional lateral constraints and compute fixed vertex bounds."""
    locked, ids = vertices
    _, ceiling, _, sections, crossfall = constraints
    if ceiling is not None and (
        ceiling.shape != heights.shape or np.isnan(ceiling).any()
    ):
        raise ValueError("Invalid terrain ceiling")
    upper = np.where(locked, values, np.inf if ceiling is None else ceiling.flat[ids])
    if (sections is None) != (crossfall is None):
        raise ValueError("Supply both road sections and crossfall")
    lateral = None
    if sections is not None:
        lateral = _section_weights(
            (locked, ids), heights.shape, sections, spacing, crossfall
        )

    return upper, lateral


def _curvature_stencil(grid, ids, locked, spacing, curvature):
    """Index connected triples and scale diagonal curvature limits."""
    horizontal, vertical, base, cols = grid
    if not np.isfinite(curvature) or curvature < 0:
        raise ValueError("Invalid road curvature")
    # Only use complete runs of two supported edges. A neighbouring
    # cutting, embankment or road across a gap must not pull on the fit.
    runs = []
    for start, stride in (
        (horizontal, 1),
        (vertical, cols),
        (base, cols + 1),
        (base + 1, cols - 1),
    ):
        middle = np.intersect1d(start, start + stride)
        triples = np.column_stack((middle - stride, middle, middle + stride))
        runs.append(np.searchsorted(ids, triples))
    left, centre, right = np.vstack(runs).T
    # Split the correction between the crest and its two shoulders.
    # Moving only the middle would propagate steep verge heights inward.
    stencil = np.concatenate((left, centre, right))
    counts = np.bincount(stencil, minlength=len(ids))
    free = (counts > 0) & ~locked
    # The diagonal runs have twice the squared axial spacing.
    bound = curvature * spacing**2 * np.repeat([1, 1, 2, 2], [len(run) for run in runs])

    return left, centre, right, stencil, counts, free, bound


def _relax_curvature(values, curve, iterations):
    """Reduce excess second differences on connected vertex triples."""
    left, centre, right, stencil, counts, free, bound = curve
    for _ in range(iterations):
        delta = values[left] + values[right] - 2 * values[centre]
        excess = delta - np.clip(delta, -bound, bound)
        correction = np.bincount(
            stencil,
            weights=np.concatenate((-0.5 * excess, 2 * excess, -0.5 * excess)),
            minlength=len(values),
        )
        if np.max(abs(correction[free]), initial=0) < 1e-4:
            break
        values[free] += 0.25 * correction[free] / counts[free]


def grade_vertices(heights, cells, fixed, spacing, constraints: VertexConstraints):
    """Constrain the axial edges of selected road cells in a metric vertex grid.

    The cells mask is one smaller in each axis than the elevation grid. Keep
    protected heights and reject an infeasible proposal before writing back.
    An optional ceiling grid limits free vertices beneath elevated roads.
    Optional curvature in inverse metres softens crests and dips on connected
    triples before enforcing the hard edge bound. Optional N by 2 by 2 pairs
    of XZ points in metres from the grid origin target a crossfall ratio.
    """
    limit, _, curvature, sections, _ = constraints
    _check_vertices(heights, cells, fixed, spacing, limit)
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
    upper, lateral = _vertex_bounds(
        (locked, ids), values, heights, spacing, constraints
    )
    if curvature is not None:
        curve = _curvature_stencil(
            (horizontal, vertical, base, cols), ids, locked, spacing, curvature
        )
    # On close parallel routes the axial limit can reintroduce tilt and
    # the lateral fit can create crests. Alternate the two soft constraints
    # with the hard edge projection, keeping the latter as the final pass.
    bounds = np.full(len(edges), spacing * limit)
    passes = 16 if curvature is not None and sections is not None else 1
    iterations = 12 if passes > 1 else 48
    for _ in range(passes):
        if curvature is not None:
            _relax_curvature(values, curve, iterations)
        if lateral is not None:
            _relax_sections(values, lateral, iterations)
        np.minimum(values, upper, out=values)
        project_edges(
            values,
            edges,
            (np.where(locked, values, -np.inf), upper),
            bounds,
            1200,
        )
    if (
        not np.isfinite(values).all()
        or (abs(np.diff(values[edges], axis=1)[:, 0]) > bounds).any()
    ):
        raise ValueError("Incompatible fixed heights on road grid")
    heights.flat[ids] = values


def project_edges(values, edges, interval, bounds, iterations):
    """Share each excess rise between free samples, averaging competing corrections."""
    # Direct vertex pairs use a difference. Metre-centre stencils use
    # the difference between two four-sample corner averages.
    lower, upper = interval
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


def _wall_samples(centre, route, masks, geometry, ground):
    """Keep only samples supported by the vertical extent of adjacent walls."""
    a, b = centre
    line, stations, heights = route
    fixed, buildings = masks
    walls, outlines = geometry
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
        return local
    return {}


def _wall_targets(terrain, samples, protection, routes_and_decks, walls):
    """Collect local corrections away from deck overlaps and protected cells."""
    ground, survey, mask, limit = (
        terrain.ground,
        terrain.original,
        terrain.mask,
        terrain.limit,
    )
    x, z, slopes = samples
    fixed, buildings = protection
    ways, decks = routes_and_decks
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
        targets.update(
            _wall_samples(
                (a, b),
                (line, stations, heights),
                (fixed, buildings),
                (walls, outlines),
                ground,
            )
        )

    return targets


def reconcile_walls(terrain, fixed, buildings, walls, routes):
    """Refit shared road and wall samples within the mapped width and vertical wall extent."""
    ground, mask, limit = terrain.ground, terrain.mask, terrain.limit
    ways, _ = routes
    x, z, slopes = road_slopes(ground, mask)
    if not walls or not ways or not (slopes > limit).any():
        return 0
    targets = _wall_targets(terrain, (x, z, slopes), (fixed, buildings), routes, walls)
    cols = mask.shape[1]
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
    project_edges(values, edges, (lower, upper), np.tile(target, 4), 100)
    project_edges(values, edges, (lower, upper), np.full(len(edges), limit), 200)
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


def _restore_edges(grids, mask, stations, before, limit):
    """Restore survey support until every previously safe edge is safe again."""
    ground, original = grids
    x, z = stations
    rows, cols = mask.shape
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


def _steep_stencil(mask, x, z, steep):
    """Select interior support around steep cells."""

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

    return cells, edges, local


def constrain_edges(grids, mask, adjustable, limit, profile):
    """Refine only around residual steep road cells, then check the stored surface."""
    ground, original = grids
    x, z, before = road_slopes(original, mask)
    _, _, after = road_slopes(ground, mask)
    steep = after > limit
    if not steep.any():
        return x, z, before, after
    cells, edges, local = _steep_stencil(mask, x, z, steep)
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
    project_edges(values, edges, (lower, upper), target, 200)
    # Where fixed banks conflict, prioritise keeping previously usable
    # edges and avoid making the initial profile's remaining cliffs worse.
    project_edges(values, edges, (lower, upper), original_bound, 60)
    project_edges(values, edges, (lower, upper), np.where(safe, limit, fitted), 50)
    ground[cells] = values

    _restore_edges(grids, mask, (x, z), before, limit)
    return x, z, before, after
