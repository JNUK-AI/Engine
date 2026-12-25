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
    from orion_geography_io import constrain_edges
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


def edge_points(edge):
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
    points = list(edge_points(roof.exterior))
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
    from orion_geography_mesh import _grid_measurements
    _grid_measurements(audit, heights, roads, sampling)

from orion_geography_mesh import (
    _path_groups,
    _neighbour_range,
    _path_kernels,
    _relax_paths,
    _guard_paths,
    grade_paths,
    _fit_grid_patch,
    _check_repair,
    _free_corners,
    _repair_candidates,
    _repair_rows,
    _patch_changes,
    repair_grid_roads,
    _measurement_names,
    _stations,
    _road_metrics,
    _tyre_metrics,
    _report_breaches,
    _grid_measurements,
)
from orion_geography_io import (
    _section_weights,
    _relax_sections,
    _check_vertices,
    _vertex_bounds,
    _curvature_stencil,
    _relax_curvature,
    grade_vertices,
    project_edges,
    supported_banks,
    edge_stencil,
    _wall_samples,
    _wall_targets,
    reconcile_walls,
    _restore_edges,
    _steep_stencil,
    constrain_edges,
)
