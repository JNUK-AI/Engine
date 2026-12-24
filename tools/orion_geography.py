"""Optional offline preparation of north-first, one-metre terrain grids."""

import math
from typing import NamedTuple
import numpy as np
import rasterio
from rasterio.windows import Window
import shapely as sh
from shapely.ops import substring


class MosaicGrid(NamedTuple):
    """Projected north-west corner in metres, pixel dimensions and EPSG code."""

    west: float
    north: float
    width: int
    depth: int
    epsg: int


class RoadConstraints(NamedTuple):
    """Optional carriageway mask, rise/run bound, independent survey and sections."""

    road_mask: np.ndarray | None = None
    limit: float = 0.30
    original: np.ndarray | None = None
    sections: list | None = None


class GridSampling(NamedTuple):
    """Vertex spacing, local origin, sample step, baseline and optional wheel offsets in metres."""

    spacing: float
    origin: tuple
    step: float
    span: float
    limits: dict
    tyres: tuple | None = None


class VertexConstraints(NamedTuple):
    """Edge grade and optional ceiling, curvature, lateral sections and crossfall."""

    limit: float
    ceiling: np.ndarray | None = None
    curvature: float | None = None
    sections: np.ndarray | None = None
    crossfall: float | None = None


class _RoadBlend(NamedTuple):
    """Borrow accumulation grids until all intersecting profiles have contributed."""

    total: np.ndarray
    weights: np.ndarray
    influence: np.ndarray
    relief: np.ndarray | None


def mosaic(paths, extent: MosaicGrid, *, nodata=None):
    """Read aligned elevation tiles into a float32 grid in metres.

    West and north locate the outer corner in the projected CRS. Later paths
    replace earlier data on overlaps. Reject misregistration or uncovered cells.
    An explicit datum can replace masked pixels inside tiles, for example tidal
    water in a distant landscape. Uncovered tile gaps still fail.
    """
    west, north, width, depth, epsg = extent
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


def _check_reference(ground, road_mask, original):
    """Validate optional mask and independent survey grid."""

    if road_mask is not None and (
        road_mask.shape != ground.shape or road_mask.dtype != np.bool_
    ):
        raise ValueError("Expected a matching boolean carriageway mask")
    if original is not None and (
        original.shape != ground.shape or np.shares_memory(original, ground)
    ):
        raise ValueError("Expected a separate matching pre-repair grid")


def _check_road_grids(ground, blocked, constraints):
    """Validate survey and mask alignment before making in-place edits."""
    road_mask, limit, original, _ = constraints
    if ground.ndim != 2 or ground.dtype.kind != "f":
        raise ValueError("Expected a floating-point terrain grid")
    if blocked.shape != ground.shape or blocked.dtype != np.bool_:
        raise ValueError("Expected a matching boolean protection mask")
    if limit <= 0 or not np.isfinite(limit):
        raise ValueError("Expected a positive finite slope limit")
    _check_reference(ground, road_mask, original)


def _blend_line(line, samples, coverage, terrain, blend):
    """Accumulate the profile in bounded windows without counting overlaps twice."""
    stations, heights = samples
    radius, margin, policy = coverage
    ground, blocked, road_mask, infer = terrain
    total, weights, influence, relief = blend
    for start in np.arange(0, line.length, 100):
        end = min(start + 100, line.length)
        left, top, right, bottom = substring(line, start, end).bounds
        z, x = np.mgrid[
            max(0, int(top - margin)) : min(ground.shape[0], int(bottom + margin + 1)),
            max(0, int(left - margin)) : min(ground.shape[1], int(right + margin + 1)),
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


def _blend_roads(ways, sections, terrain, blend):
    """Process clipped alignments using the policy of the original road."""
    ground = terrain[0]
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
            _blend_line(
                line, (stations, heights), (radius, margin, policy), terrain, blend
            )


def grade_roads(
    ground, ways, blocked, constraints: RoadConstraints = RoadConstraints()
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
    _check_road_grids(ground, blocked, constraints)
    road_mask, limit, original, sections = constraints
    infer = road_mask is None
    if infer:
        road_mask = np.zeros_like(blocked)
    total = np.zeros_like(ground)
    weights = np.zeros_like(ground)
    influence = np.zeros_like(ground)
    relief = np.zeros_like(ground) if sections is not None else None
    _blend_roads(
        ways,
        sections,
        (ground, blocked, road_mask, infer),
        _RoadBlend(total, weights, influence, relief),
    )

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
    return constrain_edges((ground, original), road_mask, active, limit, total)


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


def fit_road_grid(heights, fixed, profiles, spacing, origin=(0, 0)):
    """Fit coarse terrain vertices to (axis, width, stations, elevations) profiles.

    All dimensions are metres. Axes and the grid origin use the same east/south
    frame. Return the mask of influenced free vertices. Give every corner of a
    cell touching asphalt full support before fading over one further cell.
    Distance from the road edge determines relative influence at junctions.
    """
    if not (
        np.isfinite(spacing)
        and spacing > 0
        and heights.ndim == 2
        and heights.dtype.kind == "f"
        and heights.shape == fixed.shape
        and fixed.dtype == bool
    ):
        raise ValueError("Invalid road support grid")
    totals = np.zeros_like(heights)
    weights = np.zeros_like(heights)
    strength = np.zeros_like(heights)
    reach = math.sqrt(2) * spacing
    for line, width, stations, levels in profiles:
        margin = width / 2 + reach + spacing
        # Bound temporary arrays even for long diagonal routes. Partition by
        # station so a bend or chunk boundary cannot count the same sample twice.
        for start in np.arange(0, line.length, 75):
            piece = substring(line, start, min(start + 75, line.length))
            bounds = np.array(piece.bounds).reshape(2, 2) - origin
            x, z = np.maximum(0, np.floor((bounds[0] - margin) / spacing).astype(int))
            end_x, end_z = np.minimum(
                heights.shape[::-1],
                np.ceil((bounds[1] + margin) / spacing).astype(int) + 1,
            )
            if end_x <= x or end_z <= z:
                continue
            j, i = np.mgrid[z:end_z, x:end_x]
            q = sh.points(i * spacing + origin[0], j * spacing + origin[1])
            d = sh.distance(line, q)
            u = sh.line_locate_point(line, q)
            use = (d < margin) & (u >= start) & (u < start + 75)
            j, i, d, u = j[use], i[use], d[use], u[use]
            blend = np.minimum(1, (margin - d) / spacing)
            blend = blend * blend * (3 - 2 * blend)
            edge = np.maximum(0, d - width / 2)
            weight = blend / (1 + (edge / (spacing * 0.6)) ** 2) ** 2
            totals[j, i] += weight * np.interp(u, stations, levels)
            weights[j, i] += weight
            strength[j, i] = np.maximum(strength[j, i], blend)
    affected = (weights > 0) & ~fixed
    fitted = totals[affected] / weights[affected]
    heights[affected] += strength[affected] * (fitted - heights[affected])
    return affected


def _grid_triangles(points, shape):
    """Return flat vertex indices and weights on Terrain.height's NW–SE split."""
    last = np.array(shape[::-1]) - 1
    if not np.isfinite(points).all() or (points < 0).any() or (points > last).any():
        raise ValueError("Road section outside terrain grid")
    cell = np.minimum(points.astype(int), last - 1)
    u, v = np.moveaxis(points - cell, -1, 0)
    base = cell[..., 1] * shape[1] + cell[..., 0]
    corners = np.stack(
        (base, base + np.where(u > v, 1, shape[1]), base + shape[1] + 1), axis=-1
    )
    weights = np.stack((1 - np.maximum(u, v), abs(u - v), np.minimum(u, v)), axis=-1)
    return corners, weights


def _seat_support(shape, seat, spacing, origin, apron):
    """Clip terrain triangles to the full-width approach and extend the deck grade."""
    start, adjacent, width, lift = seat
    a, b = np.asarray(start), np.asarray(adjacent)
    length = np.linalg.norm(b[:2] - a[:2])
    inside = apron is None
    if inside:
        apron = length
    if (
        not all(0 < d < np.inf for d in (spacing, apron, width, length))
        or not np.isfinite([a[2], b[2], lift]).all()
    ):
        raise ValueError("Invalid deck dimensions")
    along = (b[:2] - a[:2]) / length
    side = along[::-1] * [1, -1] * width / 2
    edge = a[:2] + np.array([side, -side])
    strip = (
        np.vstack([edge, edge[::-1] + (apron if inside else -apron) * along]) - origin
    ) / spacing
    _grid_triangles(strip, shape)
    left, top = np.floor(strip.min(axis=0)).astype(int)
    right, bottom = np.ceil(strip.max(axis=0)).astype(int)
    z, x = np.mgrid[top:bottom, left:right]
    base = np.column_stack([x.ravel(), z.ravel()])
    corners = np.array([[[0, 0], [1, 0], [1, 1]], [[0, 0], [0, 1], [1, 1]]])
    faces = (base[:, None, None, :] + corners).reshape(-1, 3, 2)
    pieces = sh.intersection(sh.polygons(faces), sh.Polygon(strip))
    used = sh.area(pieces) > 0
    vertices = np.unique(faces[used].reshape(-1, 2), axis=0)
    # Both planes are affine within each clipped polygon, so all extrema
    # are at polygon vertices, including the grid diagonal crossings.
    probes = sh.get_coordinates(pieces[used])

    def plane(points):
        return (
            a[2]
            - lift
            + ((points * spacing + origin - a[:2]) @ along) * ((b[2] - a[2]) / length)
        )

    return vertices, plane(vertices), probes, plane(probes)


def deck_ceiling(shape, spans, spacing, origin):
    """Bound terrain beneath straight spans given in deck seat format.

    Return metre ceilings for each supporting vertex and infinity elsewhere.
    """
    ceiling = np.full(shape, np.inf)
    for span in spans:
        vertices, targets, _, _ = _seat_support(shape, span, spacing, origin, None)
        x, z = vertices.T
        ceiling[z, x] = np.minimum(ceiling[z, x], np.floor(targets * 100) / 100)
    return ceiling


def deck_errors(cm, seats, spacing, origin, apron):
    """Measure maximum absolute deck mismatch per approach in metres.

    With apron=None measure only protrusion above each span, allowing
    the terrain and other roads to pass underneath.
    """
    errors = []
    for seat in seats:
        _, _, probes, target = _seat_support(cm.shape, seat, spacing, origin, apron)
        corners, weights = _grid_triangles(probes, cm.shape)
        actual = (cm.flat[corners] * weights).sum(axis=1) / 100
        delta = actual - target
        errors.append(
            float(np.max(np.maximum(delta, 0) if apron is None else np.abs(delta)))
        )
    return errors


def fit_deck_seats(cm, fixed, seats, placement, *, tolerance=0.015):
    """Lock terrain supporting each deck joint and its approach strip.

    Seats contain two (east, south, height) stations, starting at the joint
    and pointing onto the deck, width and ground surfacing lift relative to
    the deck, all in metres. Round down to centimetres to avoid protrusion.
    Reject conflicting constraints before writing either grid.
    """
    spacing, origin, apron = placement
    if not 0 < tolerance < np.inf or cm.shape != fixed.shape:
        raise ValueError("Invalid seat tolerance or grid")
    changes = {}
    checks = []
    for seat in seats:
        vertices, targets, probes, expected = _seat_support(
            cm.shape, seat, spacing, origin, apron
        )
        corners, weights = _grid_triangles(probes, cm.shape)
        checks.append((corners, weights, expected))
        # Adjacent spans can share a grid vertex. Prefer the deck for which
        # it contributes most to the interpolated surface, then verify both.
        for (x, z), height in zip(vertices, targets):
            if fixed[z, x]:
                continue
            value = math.floor(height * 100 + 1e-8)
            if not -32768 <= value <= 32767:
                raise ValueError("Deck seat outside centimetre range")
            index = z * cm.shape[1] + x
            influence = weights[corners == index].max(initial=0)
            changes[index] = max(changes.get(index, (-1, 0)), (influence, value))
    for corners, weights, expected in checks:
        levels = cm.flat[corners].copy()
        for index in np.unique(corners):
            if index in changes:
                levels[corners == index] = changes[index][1]
        if np.max(abs((levels * weights).sum(axis=1) / 100 - expected)) > tolerance:
            raise ValueError("Incompatible deck or protected approach height")
    for index, (_, value) in changes.items():
        cm.flat[index] = value
        fixed.flat[index] = True


def _road_summary(values, limit):
    """Count breaches and describe the distribution including compliant samples."""
    return dict(
        samples=len(values),
        threshold=limit,
        exceeded=int(np.count_nonzero(values > limit + 1e-9)),
        max=float(values.max()),
        p95=float(np.percentile(values, 95)),
    )


def audit_grid_edges(audit, heights, cells, grid, limit):
    """Check all four axial edges per selected cell and report the NW corner."""
    spacing, origin = grid
    if (
        heights.ndim != 2
        or cells.shape != tuple(n - 1 for n in heights.shape)
        or cells.dtype != bool
        or not cells.any()
        or not (spacing > 0 and limit > 0 and np.isfinite(spacing * limit))
    ):
        raise ValueError("Invalid audit cells")
    z, x = np.nonzero(cells)
    nw, ne = heights[z, x], heights[z, x + 1]
    sw, se = heights[z + 1, x], heights[z + 1, x + 1]
    values = (
        np.maximum.reduce([abs(nw - ne), abs(nw - sw), abs(se - ne), abs(se - sw)])
        / spacing
    )
    if not np.isfinite(values).all():
        raise ValueError("Missing road cell height")
    audit.metrics["edge_grade"] = _road_summary(values, limit)
    for i in np.flatnonzero(values > limit + 1e-9):
        point = np.array([x[i], z[i]]) * spacing + origin
        audit.record(
            "review",
            "road.edge_grade",
            point,
            "Check cell edges and protected heights.",
            source="Grid cell",
            threshold=limit,
            after=float(values[i]),
        )


def audit_grid_roads(audit, heights, roads, sampling: GridSampling):
    """Measure final terrain triangles on ground roads without changing the grid.

    Supply east/south axes and widths, a vertex grid in metres, its spacing
    and origin, station interval, grade baseline and half wheelbase/track.
    Grade, crossfall and change of grade are ratios. Tyre step is in metres.
    Pass tyres=None and omit tyre_step from limits for pedestrian paths.
    Group successive breaches on one axis and report the worst station.
    """
    _grid_measurements(audit, heights, roads, sampling)


def _path_groups(rows, targets, limits):
    """Combine repeated triangle corners before projecting path gradients."""

    # Merge coincident corners before distributing corrections. The two
    # sides of a narrow path often fall in the very same triangle.
    groups = []
    for width in sorted({ix.shape[1] for ix, _, _ in rows}):
        parts = [r for r in rows if r[0].shape[1] == width]
        ix = np.vstack([r[0] for r in parts])
        weights = np.vstack([r[1] for r in parts])
        bounds = np.concatenate([np.full(len(i), targets[k]) for i, _, k in parts])
        checks = np.concatenate([np.full(len(i), limits[k]) for i, _, k in parts])
        for i in range(1, width):
            for j in range(i):
                same = ix[:, i] == ix[:, j]
                weights[same, j] += weights[same, i]
                weights[same, i] = 0
        groups.append((ix, weights, bounds, checks))

    return groups


def _neighbour_range(cm, ids):
    """Return per-vertex bounds in metres from the surrounding samples."""

    z, x = np.unravel_index(ids, cm.shape)
    neighbours = np.array(
        [
            cm[(z + j).clip(0, cm.shape[0] - 1), (x + i).clip(0, cm.shape[1] - 1)]
            for j in (-1, 0, 1)
            for i in (-1, 0, 1)
        ]
    )
    low = neighbours.min(axis=0) * 0.01
    high = neighbours.max(axis=0) * 0.01

    return low, high


def _path_kernels(fixed, ids, initial, groups):
    """Separate free vertex influence from rounded audit limits."""

    free = ~fixed.flat[ids]
    kernels = []
    guards = []
    for ix, w, bounds, checks in groups:
        index = np.searchsorted(ids, ix)
        ceiling = np.maximum(abs((initial[index] * w).sum(axis=1)), checks * 100)
        guards.append((index, w, ceiling))
        influence = w * free[index]
        mass = abs(influence).sum(axis=1)
        use = mass > 1e-8
        kernels.append((index[use], w[use], influence[use], mass[use], bounds[use]))

    return kernels, guards


def _relax_paths(values, kernels, low, high):
    """Spread excess slope over free neighbouring vertices."""

    for _ in range(160):
        total = np.zeros_like(values)
        count = np.zeros_like(values)
        for index, w, influence, mass, bounds in kernels:
            rise = (values[index] * w).sum(axis=1)
            excess = rise - np.clip(rise, -bounds, bounds)
            active = abs(excess) > 1e-6
            if not active.any():
                continue
            corners = index[active].ravel()
            weight = influence[active]
            change = weight * (excess[active] / mass[active])[:, None]
            total += np.bincount(corners, weights=change.ravel(), minlength=len(values))
            count += np.bincount(
                corners, weights=abs(weight).ravel(), minlength=len(values)
            )
        delta = 0.65 * total / np.maximum(count, 0.01)
        if abs(delta).max() < 0.0001:
            break
        values = np.clip(values - delta, low, high)

    return values


def _guard_paths(rounded, initial, guards):
    """Revert rounded regressions towards the original centimetre grid."""

    # Back off only the corners involved in a regression. Each iteration
    # removes at least a centimetre of displacement, including at joins.
    while True:
        revert = np.zeros(len(initial), dtype=bool)
        for index, w, ceiling in guards:
            worse = abs((rounded[index] * w).sum(axis=1)) > ceiling + 1e-7
            revert[index[worse][w[worse] != 0]] = True
        if not revert.any():
            break
        rounded[revert] = initial[revert] + np.trunc(
            (rounded[revert] - initial[revert]) * 0.75
        )


def grade_paths(cm, fixed, paths, sampling: GridSampling, *, targets=None):
    """Fit path grades on a signed centimetre grid, retaining fixed road corners.

    Use the audit's measured triangle weights to spread excess tilt and
    curvature among free samples. Keep each corner inside the neighbouring
    terrain range. Targets guide the fit, limits reject rounded regressions.
    Return the number of adjusted vertices. Conflicts remain for review.
    """
    limits, tyres = sampling.limits, sampling.tyres
    if (
        cm.dtype.kind != "i"
        or fixed.shape != cm.shape
        or fixed.dtype != bool
        or tyres is not None
    ):
        raise ValueError("Invalid path support grid")
    if targets is None:
        targets = limits
    if targets.keys() != limits.keys() or any(
        not 0 < targets[k] <= limits[k] for k in targets
    ):
        raise ValueError("Invalid path fitting targets")
    rows = []
    _grid_measurements(None, cm * 0.01, paths, sampling, rows)
    groups = _path_groups(rows, targets, limits)
    ids = np.unique(np.concatenate([ix.ravel() for ix, _, _, _ in groups]))
    initial = cm.flat[ids].astype(float)
    original = initial * 0.01
    # Do not create a new local summit or hollow at a path edge.
    low, high = _neighbour_range(cm, ids)
    values = original.copy()
    kernels, guards = _path_kernels(fixed, ids, initial, groups)
    values = _relax_paths(values, kernels, low, high)
    rounded = np.rint(values * 100)
    _guard_paths(rounded, initial, guards)
    info = np.iinfo(cm.dtype)
    if (rounded < info.min).any() or (rounded > info.max).any():
        raise ValueError("Path correction outside height range")
    cm.flat[ids] = rounded
    return int(np.count_nonzero(rounded != initial))


def _fit_grid_patch(matrix, initial, limits, budget):
    """Project a local set of linear measurements onto their permitted ranges.

    Matrix columns measure the effect of one centimetre of vertex movement.
    Check each rounded candidate against the original individual measurements.
    """
    bad = abs(initial) > limits + 1e-9
    ceiling = np.maximum(limits, abs(initial)) + 1e-9
    # Aim 4% inside the limit for variation between sampled stations,
    # plus half a centimetre per participating vertex for rounding.
    target = np.maximum(0, limits * 0.96 - 0.5 * abs(matrix).sum(axis=1))
    norm = (matrix**2).sum(axis=1)
    movement = np.zeros(matrix.shape[1])
    best = np.zeros_like(movement, dtype=int)
    score = (int(bad.sum()), 0)
    for _ in range(100):
        before = movement.copy()
        values = initial + matrix @ movement
        for i in np.flatnonzero((abs(values) > target + 1e-9) & (norm > 0)):
            value = initial[i] + matrix[i] @ movement
            excess = value - np.clip(value, -target[i], target[i])
            movement -= matrix[i] * (excess / norm[i])
            np.clip(movement, -budget, budget, out=movement)
        rounded = np.rint(movement).astype(int)
        measured = abs(initial + matrix @ rounded)
        rank = (int((measured > limits + 1e-9).sum()), int(rounded @ rounded))
        if rank < score and (measured <= ceiling).all():
            score, best = rank, rounded
            if not score[0]:
                break
        if abs(before - movement).max() < 1e-5:
            break
    return best


def _check_repair(cm, cells, fixed, budget_cm):
    """Reject invalid grid shapes and non-integral budgets."""

    if (
        cm.ndim != 2
        or cm.dtype.kind != "i"
        or fixed.shape != cm.shape
        or cells.shape != tuple(n - 1 for n in cm.shape)
        or fixed.dtype != bool
        or cells.dtype != bool
        or not isinstance(budget_cm, int)
        or budget_cm < 0
    ):
        raise ValueError("Invalid road repair grid or budget")


def _free_corners(cells, fixed, spacing, limits, constraints):
    """Append axial edge constraints and select free road corners."""
    cols = fixed.shape[1]
    z, x = np.nonzero(cells)
    base = z * cols + x
    free = np.zeros_like(fixed)
    for stride, indices in (
        (1, np.union1d(base, base + cols)),
        (cols, np.union1d(base, base + 1)),
    ):
        ids = np.column_stack((indices, indices + stride))
        free.flat[ids] = True
        weights = np.broadcast_to(np.array([-1.0, 1.0]) / spacing, ids.shape)
        constraints.append((ids, weights, limits["grade"]))
    free &= ~fixed

    return free


def _repair_candidates(free, constraints, heights):
    """Grow patches around failing vertices to include nearly active constraints."""

    candidates = np.zeros_like(free)
    for ids, weights, limit in constraints:
        values = (heights.flat[ids] * weights).sum(axis=1)
        bad = abs(values) > limit + 1e-9
        candidates.flat[ids[bad][weights[bad] != 0]] = True
    candidates &= free
    if not candidates.any():
        return candidates
    # Include two rings of shared support where adjacent measurements
    # already consume at least 85% of their allowance. This spreads a
    # correction across the shoulder without following an entire road.
    for _ in range(2):
        expanded = candidates.copy()
        for ids, weights, limit in constraints:
            active = (candidates.flat[ids] & (weights != 0)).any(axis=1)
            values = (heights.flat[ids] * weights).sum(axis=1)
            close = active & (abs(values) > 0.85 * limit)
            expanded.flat[ids[close][weights[close] != 0]] = True
        candidates = expanded & free

    return candidates


def _repair_rows(candidates, constraints, heights):
    """Collect the signed influence of each free vertex in centimetres."""

    rows = []
    for ids, weights, limit in constraints:
        active = (candidates.flat[ids] & (weights != 0)).any(axis=1)
        for i in np.flatnonzero(active):
            influence = {}
            for index, weight in zip(ids[i], weights[i]):
                if weight and candidates.flat[index]:
                    influence[index] = influence.get(index, 0.0) + weight * 0.01
            rows.append((influence, heights.flat[ids[i]] @ weights[i], limit))

    return rows


def _patch_changes(cm, candidates, rows, budget_cm):
    """Solve each connected patch independently before applying changes."""

    # Solve independent sites separately. A tyre or triangle spanning
    # multiple candidates joins them into the same local problem.
    pending = set(np.flatnonzero(candidates))
    changed = []
    while pending:
        patch = {min(pending)}
        pending -= patch
        related = []
        while True:
            linked = [entry for entry in rows if not patch.isdisjoint(entry[0])]
            if not linked:
                break
            rows = [entry for entry in rows if patch.isdisjoint(entry[0])]
            related.extend(linked)
            patch.update(key for row, _, _ in linked for key in row if key in pending)
            pending -= patch
        ids = sorted(patch)
        matrix = np.array([[row.get(key, 0.0) for key in ids] for row, _, _ in related])
        initial = np.array([v for _, v, _ in related])
        bounds = np.array([limit for _, _, limit in related])
        delta = _fit_grid_patch(matrix, initial, bounds, budget_cm)
        for index, amount in zip(ids, delta):
            if amount:
                prior = int(cm.flat[index])
                changed.append((index, prior, prior + int(amount)))

    return changed


def repair_grid_roads(cm, masks, roads, sampling: GridSampling, *, budget_cm):
    """Correct free road vertices in a signed centimetre grid after grading.

    Use the audit's exact triangle coefficients for all tyre, section and grade
    checks. Preserve protected samples. Return the changed XZ points and their
    before/after elevations in metres. Infeasible patches stay unchanged.
    """
    cells, fixed = masks
    spacing, origin, limits = sampling.spacing, sampling.origin, sampling.limits
    _check_repair(cm, cells, fixed, budget_cm)
    heights = cm * 0.01
    constraints = []
    _grid_measurements(None, heights, roads, sampling, constraints)
    constraints = [(ix, w, limits[name]) for ix, w, name in constraints]
    cols = cm.shape[1]
    free = _free_corners(cells, fixed, spacing, limits, constraints)
    # Start with free corners of failed measurements.
    candidates = _repair_candidates(free, constraints, heights)
    if not candidates.any():
        return []
    # Include all measurements that could change, even compliant ones.
    rows = _repair_rows(candidates, constraints, heights)
    changed = _patch_changes(cm, candidates, rows, budget_cm)
    info = np.iinfo(cm.dtype)
    if any(not info.min <= new <= info.max for _, _, new in changed):
        raise ValueError("Road repair outside height range")
    result = []
    for index, prior, new in changed:
        cm.flat[index] = new
        z, x = divmod(index, cols)
        result.append((np.array([x, z]) * spacing + origin, prior * 0.01, new * 0.01))
    return result


def _measurement_names(sampling, heights):
    """Validate dimensions and require exactly the applicable measurement limits."""
    spacing, _, step, span, limits, tyres = sampling
    names = ("grade", "crossfall", "grade_change")
    if tyres is not None:
        names += ("tyre_step",)
    if (
        set(limits) != set(names)
        or (tyres is not None and len(tyres) != 2)
        or any(
            not np.isfinite(x) or x <= 0
            for x in (
                spacing,
                step,
                span,
                *(tyres if tyres is not None else ()),
                *limits.values(),
            )
        )
    ):
        raise ValueError("Invalid grid audit profile")
    if heights.ndim != 2 or min(heights.shape) < 2:
        raise ValueError("Invalid grid audit terrain")

    return names


def _stations(line, width, step, span):
    """Construct centreline, lateral directions and adjoining sample locations."""

    if not (line.length > 0 and width > 0 and np.isfinite(line.length + width)):
        raise ValueError("Invalid road dimensions")

    def at(distance):
        return sh.get_coordinates(sh.line_interpolate_point(line, distance))

    # Include a midpoint even on short pieces. Follow the mapped bends
    # rather than extrapolating a tangent into a neighbouring bank.
    run = min(span, line.length / 2)
    stations = np.unique(
        np.r_[np.arange(0, line.length, step), line.length / 2, line.length]
    )
    centre = at(stations)
    before = np.maximum(0, stations - run)
    after = np.minimum(line.length, stations + run)
    axis = at(np.minimum(line.length, stations + step / 2)) - at(
        np.maximum(0, stations - step / 2)
    )
    length = np.linalg.norm(axis, axis=1)
    if (length == 0).any():
        raise ValueError("Undefined road direction")
    axis /= length[:, None]
    right = axis[:, ::-1] * [-1, 1]
    side = right * width * 0.4
    prev, following = at(before), at(after)

    return stations, centre, axis, right, side, prev, following, before, after


def _road_metrics(frame, width, measure):
    """Measure forward and backward grades, grade change and crossfall."""
    stations, centre, _, _, side, prev, following, before, after = frame
    ahead = np.divide(
        1.0, after - stations, out=np.zeros_like(after), where=after > stations
    )
    behind = np.divide(
        1.0, stations - before, out=np.zeros_like(before), where=stations > before
    )
    up = measure(
        "grade",
        np.stack((centre, following), axis=1),
        np.column_stack((-ahead, ahead)),
    )
    down = measure(
        "grade",
        np.stack((prev, centre), axis=1),
        np.column_stack((-behind, behind)),
    )
    coefficients = np.column_stack((behind, -behind - ahead, ahead))
    coefficients[[0, -1]] = 0
    change = measure(
        "grade_change", np.stack((prev, centre, following), axis=1), coefficients
    )
    crossfall = measure(
        "crossfall",
        np.stack((centre + side, centre - side), axis=1),
        np.array([1.0, -1.0]) / (0.8 * width),
    )
    measured = dict(
        grade=np.maximum(up, down),
        crossfall=crossfall,
        grade_change=change,
    )

    return measured


def _tyre_metrics(tyres, frame, measure):
    """Compare the tyre heights at each lateral vehicle pose."""
    _, centre, axis, right, side = frame[:5]
    half_base, half_track = tyres
    offsets = np.array(
        [[a, b] for a in (-half_base, half_base) for b in (-half_track, half_track)]
    )
    wheels = (
        axis[:, None, :] * offsets[None, :, 0, None]
        + right[:, None, :] * offsets[None, :, 1, None]
    )
    poses = centre[:, None, :] + side[:, None, :] * np.array([-1, 0, 1])[None, :, None]
    contacts = poses[:, :, None, :] + wheels[:, None, :, :]
    steps = measure(
        "tyre_step",
        np.stack(
            (contacts, np.broadcast_to(poses[:, :, None, :], contacts.shape)),
            axis=-2,
        ),
        [1.0, -1.0],
    )

    return poses, steps


def _report_breaches(audit, measurement, route, frame, contact):
    """Report the worst station in each contiguous group of violations."""
    name, values, limit = measurement
    number, width, tyres = route
    stations, centre, axis = frame[:3]
    poses, steps = contact
    bad = np.flatnonzero(values > limit + 1e-9)
    if not len(bad):
        return
    for group in np.split(bad, np.flatnonzero(np.diff(bad) > 1) + 1):
        peak = group[np.argmax(values[group])]
        point = centre[peak]
        if name == "tyre_step":
            point = poses[peak, steps[peak].max(axis=1).argmax()]
        audit.record(
            "review",
            ("path." if tyres is None else "road.") + name,
            point,
            "Inspect the supporting terrain triangles.",
            source=(f"Path {number}" if tyres is None else f"Ground road {number}"),
            width_m=float(width),
            after=float(values[peak]),
            threshold=limit,
            stations=len(group),
            distance_m=float(stations[peak]),
            bearing_deg=float(
                np.degrees(np.arctan2(axis[peak, 0], -axis[peak, 1])) % 360
            ),
        )


def _grid_measurements(audit, heights, roads, sampling, constraints=None):
    """Share the exact linear measurements between inspection and correction."""
    names = _measurement_names(sampling, heights)
    spacing, origin, step, span, limits, tyres = sampling

    def measure(name, points, coefficients):
        corners, weights = _grid_triangles((points - origin) / spacing, heights.shape)
        weights = weights * np.asarray(coefficients)[..., None]
        levels = (heights.flat[corners] * weights).sum(axis=(-2, -1))
        if not np.isfinite(levels).all():
            raise ValueError("Missing road height")
        if constraints is not None:
            constraints.append(
                (
                    corners.reshape(levels.size, -1),
                    weights.reshape(levels.size, -1),
                    name,
                )
            )
        return abs(levels)

    samples = {name: [] for name in names}
    for number, (line, width) in enumerate(roads, 1):
        frame = _stations(line, width, step, span)
        measured = _road_metrics(frame, width, measure)
        poses = steps = None
        if tyres is not None:
            poses, steps = _tyre_metrics(tyres, frame, measure)
            measured["tyre_step"] = steps.max(axis=(1, 2))
        for name, values in measured.items():
            # Endpoints have only a one-sided grade, so they cannot
            # contribute a change-of-grade measurement.
            samples[name].append(values[1:-1] if name == "grade_change" else values)
            if audit is None:
                continue
            _report_breaches(
                audit,
                (name, values, limits[name]),
                (number, width, tyres),
                frame,
                (poses, steps),
            )
    if not samples["grade"]:
        raise ValueError("No ground routes to audit")
    if audit is None:
        return
    for name, arrays in samples.items():
        values = np.concatenate(arrays)
        audit.metrics[name] = _road_summary(values, limits[name])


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
